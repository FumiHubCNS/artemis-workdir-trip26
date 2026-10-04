#ifndef ART_SAMIDARE_EVENTBUILDER_H
#define ART_SAMIDARE_EVENTBUILDER_H
#include "TSamidareWaveformBuilder.h"
#include <algorithm>
#include <set>

namespace art { namespace samidare {
struct TWaveformReference {
   TSourceKey source;
   std::uint64_t timestamp = 0;
   std::uint64_t entry = 0;
};
struct TBuiltEvent {
   std::uint64_t timestamp = 0;
   std::vector<std::uint64_t> entries;
   bool ambiguous = false;
};

// Offline index builder: sorting before matching avoids chip completion-order
// assumptions. Caller must exclude missing-start waveforms and separate runs.
// Window is inclusive and anchored to the earliest time, never transitive.
inline std::vector<TBuiltEvent> BuildEvents(std::vector<TWaveformReference> refs,
                                           std::uint64_t window = 0)
{
   std::stable_sort(refs.begin(), refs.end(), [](const auto &a, const auto &b) {
      return a.timestamp < b.timestamp;
   });
   std::vector<TBuiltEvent> events;
   std::set<TSourceKey> sources;
   for (const auto &ref : refs) {
      const bool duplicate = !events.empty() &&
         ref.timestamp - events.back().timestamp <= window && sources.count(ref.source);
      if (duplicate) events.back().ambiguous = true;
      if (events.empty() || ref.timestamp - events.back().timestamp > window ||
          sources.count(ref.source)) {
         events.push_back({ref.timestamp, {}, duplicate});
         sources.clear();
      }
      events.back().entries.push_back(ref.entry);
      sources.insert(ref.source);
   }
   return events;
}
} }
#endif
