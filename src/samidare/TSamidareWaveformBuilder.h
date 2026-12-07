#ifndef ART_SAMIDARE_WAVEFORMBUILDER_H
#define ART_SAMIDARE_WAVEFORMBUILDER_H

#include "TSamidareBlock.h"
#include <deque>
#include <map>
#include <utility>
#include <vector>

namespace art { namespace samidare {

// Quality is descriptive: ADC values are never padded, dropped or reordered.
enum EWaveformQuality : std::uint32_t {
   kMissingStart = 1u << 0,
   kSampleDiscontinuity = 1u << 1,
   kTimestampRegression = 1u << 2,
   kEndOfInput = 1u << 3, // EOF/reset-epoch end; no next sample zero in this epoch
   kSafetyLimit = 1u << 4
};

struct TSourceKey {
   std::uint16_t boardId = 0;
   std::uint8_t chip = 0;
   bool operator<(const TSourceKey &rhs) const
   { return std::make_pair(boardId, chip) < std::make_pair(rhs.boardId, rhs.chip); }
};

struct TWaveformGroup {
   TSourceKey key;
   std::uint32_t quality = 0;
   std::vector<std::uint16_t> sampleNumbers;
   std::vector<std::uint64_t> timestamps;
   std::array<std::vector<std::uint16_t>, kNumChannels> adc;
   bool HasStart() const { return !(quality & kMissingStart); }
};

// One ordered stream per (board,chip). A non-increasing sample starts a new
// acquisition, matching samidare_lib.get_raw_pulses (including missing zero).
// No assumed trigger length, timestamp period, or chip interleaving order.
class TSamidareWaveformBuilder {
public:
   void Reset() { fActive.clear(); fReady.clear(); }
   void Push(const TSamidareBlock &block)
   {
      const TSourceKey key{block.boardId, block.chip};
      auto it = fActive.find(key);
      if (it != fActive.end() && (block.sample <= it->second.sampleNumbers.back() ||
                                it->second.timestamps.size() >= 256)) {
         if (it->second.timestamps.size() >= 256 && block.sample > it->second.sampleNumbers.back())
            it->second.quality |= kSafetyLimit;
         Finish(it);
      }
      auto &wave = fActive[key];
      if (wave.timestamps.empty()) {
         wave.key = key;
         if (block.sample != 0) wave.quality |= kMissingStart;
      } else {
         if (static_cast<unsigned>(block.sample) != wave.sampleNumbers.back() + 1u)
            wave.quality |= kSampleDiscontinuity;
         if (block.timestamp < wave.timestamps.back()) wave.quality |= kTimestampRegression;
      }
      wave.sampleNumbers.push_back(block.sample);
      wave.timestamps.push_back(block.timestamp);
      for (std::size_t ch = 0; ch < kNumChannels; ++ch) wave.adc[ch].push_back(block.adc[ch]);
   }
   void Flush()
   {
      while (!fActive.empty()) {
         auto it = fActive.begin();
         it->second.quality |= kEndOfInput;
         Finish(it);
      }
   }
   void FlushBoard(std::uint16_t board)
   {
      for (auto it = fActive.begin(); it != fActive.end();) {
         if (it->first.boardId != board) { ++it; continue; }
         it->second.quality |= kEndOfInput;
         auto done = it++;
         Finish(done);
      }
   }
   void FlushSource(TSourceKey key)
   {
      auto it = fActive.find(key);
      if (it == fActive.end()) return;
      it->second.quality |= kEndOfInput;
      Finish(it);
   }
   bool Pop(TWaveformGroup &wave)
   {
      if (fReady.empty()) return false;
      wave = std::move(fReady.front());
      fReady.pop_front();
      return true;
   }
private:
   using Active = std::map<TSourceKey, TWaveformGroup>;
   void Finish(Active::iterator it)
   {
      fReady.push_back(std::move(it->second));
      fActive.erase(it);
   }
   Active fActive;
   std::deque<TWaveformGroup> fReady;
};
} }
#endif
