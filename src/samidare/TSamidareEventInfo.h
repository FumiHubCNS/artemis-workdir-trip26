#ifndef ART_TSAMIDAREEVENTINFO_H
#define ART_TSAMIDAREEVENTINFO_H
#include "TObject.h"
namespace art {
class TSamidareEventInfo : public TObject {
public:
   ULong64_t eventNumber = 0;
   ULong64_t timestamp = 0;
   UInt_t inputFileIndex = 0;
   UShort_t boardId = 0;
   UInt_t chipMask = 0;
   UInt_t missingChipMask = 0;
   UInt_t quality = 0;
   Bool_t complete = false; // chip coverage, not waveform quality
   Bool_t ambiguous = false;
   Bool_t built = false; // false for the legacy waveform-only mode
   ClassDefOverride(TSamidareEventInfo, 1)
};
}
#endif
