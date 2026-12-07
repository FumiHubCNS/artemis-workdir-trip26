#ifndef ART_SAMIDARE_RESETEPOCHS_H
#define ART_SAMIDARE_RESETEPOCHS_H
#include "TSamidareWaveformBuilder.h"
#include <set>
#include <stdexcept>

namespace art { namespace samidare {
// A capture has at most one startup reset. Sources without an observed reset
// are assumed to contain only post-reset data. This is not general clock sync.
class TSamidareResetEpochs {
public:
   void Scan(const TSamidareBlock &block)
   {
      if (!Regressed(block)) return;
      if (!fResetSources.insert({block.boardId, block.chip}).second)
         throw std::runtime_error("Multiple timestamp resets in one source; expected one startup reset");
   }
   bool HasReset() const { return !fResetSources.empty(); }
   bool HasReset(TSourceKey key) const { return fResetSources.count(key); }
   void Rewind() { fPrevious.clear(); fAdvanced.clear(); }
   unsigned Epoch(const TSamidareBlock &block)
   {
      const TSourceKey key{block.boardId, block.chip};
      if (Regressed(block)) {
         if (!fResetSources.count(key) || !fAdvanced.insert(key).second)
            throw std::runtime_error("Input reset boundaries changed after prescan");
      }
      return !fResetSources.count(key) || fAdvanced.count(key) ? 1 : 0;
   }
private:
   bool Regressed(const TSamidareBlock &block)
   {
      if (block.sample != 0) return false;
      const TSourceKey key{block.boardId, block.chip};
      const auto it = fPrevious.find(key);
      const bool regressed = it != fPrevious.end() && block.timestamp < it->second;
      fPrevious[key] = block.timestamp;
      return regressed;
   }
   std::map<TSourceKey, std::uint64_t> fPrevious;
   std::set<TSourceKey> fResetSources, fAdvanced;
};
} }
#endif
