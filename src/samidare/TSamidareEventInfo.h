#ifndef ART_TSAMIDAREEVENTINFO_H
#define ART_TSAMIDAREEVENTINFO_H
#include "TObject.h"
#include <vector>
namespace art {
class TSamidareEventInfo : public TObject {
public:
   ULong64_t eventNumber = 0;
   ULong64_t timestamp = 0;
   UInt_t inputFileIndex = 0;
   UShort_t boardId = 0;
   UInt_t chipMask = 0;
   UInt_t missingChipMask = 0;
   // Aligned with InputFiles, including boards with no waveform in this event.
   std::vector<UInt_t> boardIds;
   std::vector<ULong64_t> hardwareBoardIds; // full hardware IDs; empty in manual legacy mode
   std::vector<UInt_t> boardChipMasks;
   std::vector<UInt_t> boardMissingChipMasks;
   UInt_t quality = 0;
   Bool_t complete = false; // chip coverage, not waveform quality
   Bool_t ambiguous = false;
   Bool_t built = false; // false for the legacy waveform-only mode
   Int_t resetEpoch = -1; // 0: before startup reset, 1: after; -1: unbuilt/unclassified
   ClassDefOverride(TSamidareEventInfo, 4)
};
}
#endif
