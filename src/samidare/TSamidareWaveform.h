#ifndef ART_TSAMIDAREWAVEFORM_H
#define ART_TSAMIDAREWAVEFORM_H
#include "TObject.h"
#include "TSamidareWaveformBuilder.h"
#include <vector>

namespace art {
// Persistent channel waveform. All three vectors have the same length.
class TSamidareWaveform : public TObject {
public:
   UShort_t boardId = 0;
   UChar_t chip = 0;
   UChar_t channel = 0;
   UInt_t quality = 0;
   ULong64_t firstTimestamp = 0; // first observed sample, not necessarily zero
   ULong64_t startTimestamp = 0; // valid only when HasStart() is true
   std::vector<UShort_t> sampleNumbers;
   std::vector<ULong64_t> timestamps;
   std::vector<UShort_t> adc;

   bool HasStart() const { return !(quality & samidare::kMissingStart); }
   void Assign(const samidare::TWaveformGroup &group, std::size_t ch);
   ClassDefOverride(TSamidareWaveform, 1)
};
}
#endif
