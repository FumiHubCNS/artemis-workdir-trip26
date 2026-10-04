#ifndef ART_SAMIDARE_STREAMINGEVENTBUILDER_H
#define ART_SAMIDARE_STREAMINGEVENTBUILDER_H
#include "TSamidareWaveformBuilder.h"
#include <stdexcept>

namespace art { namespace samidare {
struct TWaveformEvent {
   std::uint64_t timestamp = 0;
   unsigned chipMask = 0;
   std::uint32_t quality = 0;
   bool ambiguous = false;
   std::vector<TWaveformGroup> waveforms;
};

// One board and one timestamp epoch per capture. Sample-zero timestamps must
// be nondecreasing within each chip. Completion order between chips is arbitrary.
class TSamidareStreamingEventBuilder {
public:
   void Reset(std::uint64_t window, unsigned expectedMask, std::size_t maxBuffered)
   {
      if (!expectedMask || expectedMask > 0xff || !maxBuffered)
         throw std::invalid_argument("Invalid event builder configuration");
      fWindow = window; fExpectedMask = expectedMask; fMaxBuffered = maxBuffered;
      fPending.clear(); fSeenMask = 0; fStarts.fill(0);
      fEnd = false; fNextAmbiguous = false;
   }
   void Observe(const TSamidareBlock &block)
   {
      if (block.chip >= 8 || !(fExpectedMask & (1u << block.chip)))
         throw std::runtime_error("Chip outside ExpectedChipMask");
      if (block.sample != 0) return;
      const unsigned bit = 1u << block.chip;
      if ((fSeenMask & bit) && block.timestamp < fStarts[block.chip])
         throw std::runtime_error("Sample-zero timestamp regressed; split reset epochs into separate files");
      fStarts[block.chip] = block.timestamp;
      fSeenMask |= bit;
   }
   void Push(TWaveformGroup wave)
   {
      if (!wave.HasStart() || wave.timestamps.empty())
         throw std::invalid_argument("Event matching requires a sample-zero timestamp");
      if (fPending.size() >= fMaxBuffered)
         throw std::runtime_error("MaxBufferedWaveforms exceeded; check ExpectedChipMask, EventWindow and missing chips");
      const auto time = wave.timestamps.front();
      fPending.emplace(time, std::move(wave));
   }
   void Finish() { fEnd = true; }
   bool Pop(TWaveformEvent &event)
   {
      if (fPending.empty()) return false;
      const auto first = fPending.begin()->first;
      if (!fEnd) {
         if ((fSeenMask & fExpectedMask) != fExpectedMask) return false;
         for (unsigned chip = 0; chip < 8; ++chip) {
            if (!(fExpectedMask & (1u << chip))) continue;
            // Subtract only after checking ordering, avoiding overflow at first+window.
            if (fStarts[chip] <= first || fStarts[chip] - first <= fWindow) return false;
         }
      }
      event = TWaveformEvent{};
      event.timestamp = first;
      event.ambiguous = fNextAmbiguous;
      fNextAmbiguous = false;
      auto it = fPending.begin();
      while (it != fPending.end() && it->first - first <= fWindow) {
         const unsigned bit = 1u << it->second.key.chip;
         if (event.chipMask & bit) {
            event.ambiguous = fNextAmbiguous = true;
            break;
         }
         event.chipMask |= bit;
         event.quality |= it->second.quality;
         event.waveforms.push_back(std::move(it->second));
         it = fPending.erase(it);
      }
      return true;
   }
private:
   std::multimap<std::uint64_t, TWaveformGroup> fPending;
   std::array<std::uint64_t, 8> fStarts{};
   std::uint64_t fWindow = 0;
   unsigned fExpectedMask = 0xf, fSeenMask = 0;
   std::size_t fMaxBuffered = 4096;
   bool fEnd = false, fNextAmbiguous = false;
};
} }
#endif
