#ifndef ART_SAMIDARE_STREAMINGEVENTBUILDER_H
#define ART_SAMIDARE_STREAMINGEVENTBUILDER_H
#include "TSamidareWaveformBuilder.h"
#include <set>
#include <algorithm>
#include <stdexcept>

namespace art { namespace samidare {
struct TWaveformEvent {
   std::uint64_t timestamp = 0; // Selected anchor (first arrival or earliest pending time)
   unsigned chipMask = 0;
   std::uint32_t quality = 0;
   bool ambiguous = false;
   bool complete = false;
   std::vector<TWaveformGroup> waveforms;
};

// Sample-zero timestamps must be nondecreasing within each (board, chip).
// Arrival order across sources is unrestricted. All sources must advance past
// the upper window boundary (or EOF) before an event can be finalized.
class TSamidareStreamingEventBuilder {
public:
   void Reset(std::uint64_t before, std::uint64_t after, unsigned expectedMask,
              std::size_t maxBuffered, const std::vector<std::uint16_t> &boards, bool earliestAnchor = false)
   {
      if (!expectedMask || expectedMask > 0xff || !maxBuffered || boards.empty())
         throw std::invalid_argument("Invalid event builder configuration");
      fEarliestAnchor = earliestAnchor;
      fBefore = before; fAfter = after; fMaxBuffered = maxBuffered;
      fPending.clear(); fSources.clear();
      for (auto board : boards)
         for (unsigned chip = 0; chip < 8; ++chip)
            if (expectedMask & (1u << chip)) fSources[{board, static_cast<std::uint8_t>(chip)}] = {};
   }
   // Compatibility for single-board callers of the previous forward window API.
   void Reset(std::uint64_t window, unsigned expectedMask, std::size_t maxBuffered)
   { Reset(0, window, expectedMask, maxBuffered, {0}); }

   void Observe(const TSamidareBlock &block)
   {
      const TSourceKey key{block.boardId, block.chip};
      auto it = fSources.find(key);
      if (it == fSources.end()) throw std::runtime_error("Board/chip outside configured event sources");
      if (block.sample != 0) return;
      auto &source = it->second;
      if (source.seen && block.timestamp < source.start)
         throw std::runtime_error("Sample-zero timestamp regressed within a board/chip; separate reset epochs");
      source.start = block.timestamp;
      source.seen = true;
   }
   void Push(TWaveformGroup wave)
   {
      if (!wave.HasStart() || wave.timestamps.empty() || !fSources.count(wave.key))
         throw std::invalid_argument("Event matching requires a configured source and sample-zero timestamp");
      if (fPending.size() >= fMaxBuffered)
         throw std::runtime_error("MaxBufferedWaveforms exceeded; reduce ReadChunkBytes or check event windows/missing chips");
      fPending.push_back(std::move(wave));
   }
   void FinishBoard(std::uint16_t board)
   {
      for (auto &source : fSources)
         if (source.first.boardId == board) source.second.finished = true;
   }
   void FinishSource(TSourceKey key)
   {
      auto it = fSources.find(key);
      if (it != fSources.end()) it->second.finished = true;
   }
   void Finish() { for (auto &source : fSources) source.second.finished = true; }

   std::vector<std::uint16_t> WaitingBoards() const
   {
      std::set<std::uint16_t> boards;
      if (!fPending.empty()) {
         const auto anchor = Anchor();
         for (const auto &entry : fSources) {
            const auto &source = entry.second;
            if (!source.finished && (!source.seen || source.start <= anchor || source.start - anchor <= fAfter))
               boards.insert(entry.first.boardId);
         }
      }
      return {boards.begin(), boards.end()};
   }

   // Monitoring can emit already completed waveforms without waiting for other
   // sources. Late arrivals then form separate events, never amend past events.
   bool Pop(TWaveformEvent &event, bool waitForSources = true)
   {
      if (fPending.empty()) return false;
      const auto anchor = Anchor();
      if (waitForSources) for (const auto &entry : fSources) {
         const auto &source = entry.second;
         if (source.finished) continue;
         if (!source.seen || source.start <= anchor || source.start - anchor <= fAfter) return false;
      }
      event = TWaveformEvent{};
      event.timestamp = anchor;
      std::set<TSourceKey> matched;
      for (auto it = fPending.begin(); it != fPending.end();) {
         const auto time = it->timestamps.front();
         // Difference comparisons avoid overflow at the uint64 boundaries.
         const bool inside = time < anchor ? anchor - time <= fBefore : time - anchor <= fAfter;
         if (!inside) { ++it; continue; }
         if (!matched.insert(it->key).second) event.ambiguous = true;
         event.chipMask |= 1u << it->key.chip;
         event.quality |= it->quality;
         event.waveforms.push_back(std::move(*it));
         it = fPending.erase(it);
      }
      event.complete = matched.size() == fSources.size();
      return true;
   }
private:
   std::uint64_t Anchor() const
   {
      if (!fEarliestAnchor) return fPending.front().timestamps.front();
      return std::min_element(fPending.begin(), fPending.end(), [](const auto &a, const auto &b) {
         return a.timestamps.front() < b.timestamps.front();
      })->timestamps.front();
   }
   bool fEarliestAnchor = false;
   struct Source { std::uint64_t start = 0; bool seen = false, finished = false; };
   std::map<TSourceKey, Source> fSources;
   std::deque<TWaveformGroup> fPending;
   std::uint64_t fBefore = 0, fAfter = 0;
   std::size_t fMaxBuffered = 4096;
};
} }
#endif
