#ifndef ART_TSAMIDAREEVENTSTORE_H
#define ART_TSAMIDAREEVENTSTORE_H

#include "IEventStore.h"
#include "TProcessor.h"
#include "TSamidareWaveformBuilder.h"
#include "TSamidareStreamingEventBuilder.h"
#include "TSamidareResetEpochs.h"
#include <memory>

namespace art {
class TEventHeader;
class TSamidareEventInfo;
class TSegmentedData;
namespace samidare { class TSamidareMultiFileReader; }
}
class TClonesArray;

namespace art {
class TSamidareEventStore : public TProcessor, public IEventStore {
public:
   TSamidareEventStore();
   ~TSamidareEventStore() override;
   TSamidareEventStore(const TSamidareEventStore &) = delete;
   TSamidareEventStore &operator=(const TSamidareEventStore &) = delete;
   void Init(TEventCollection *col) override;
   void Process() override;
   Int_t GetRunNumber() const override { return 0; }
   const char *GetRunName() const override { return "samidare"; }

private:
   Bool_t fEarliestAnchor = kFALSE;
   bool ReadNextBatch();
   void QueueCompletedWaveforms();
   void EmitCompletedWaveform(const samidare::TWaveformGroup &waveform);
   void EmitEvent(const samidare::TWaveformEvent &event);
   void StartEpoch();

   StringVec_t fFileName;
   IntVec_t fBoardID;
   TString fMapConfig;
   std::vector<ULong64_t> fHardwareBoardIDs; //!
   TString fNameSegmented, fNameEventHeader, fNameWaveforms, fNameEventInfo;
   Bool_t fStoreWaveforms, fBuildEvents;
   Int_t fDecoderVersion, fReadChunkBytes, fMaxWorkers, fMaxInputFiles, fReadRoundPauseMs;
   Long_t fEventWindow, fEventWindowBefore, fEventWindowAfter;
   Int_t fExpectedChipMask, fMaxBufferedWaveforms;
   Int_t fStartupResetScanBytes;

   TClonesArray *fChannelWaveforms = nullptr; //!
   TSamidareEventInfo *fEventInfo = nullptr; //!
   TSegmentedData *fSegmentedData = nullptr; //!
   TEventHeader *fEventHeader = nullptr; //!
   std::unique_ptr<samidare::TSamidareMultiFileReader> fReader; //!
   samidare::TSamidareWaveformBuilder fWaveformBuilder; //!
   samidare::TSamidareStreamingEventBuilder fEventBuilder; //!
   samidare::TSamidareResetEpochs fResetEpochs; //!
   std::vector<std::string> fInputPaths; //!
   std::vector<std::uint16_t> fInputBoards; //!
   unsigned fResetEpoch = 1; //!
   std::deque<samidare::TWaveformGroup> fUnbuilt; //!
   std::uint64_t fEmittedEvents = 0, fMissingStartGroups = 0; //!
   std::uint64_t fDecodedBlocks = 0, fRejectedBlocks = 0, fDroppedBytes = 0; //!

   ClassDefOverride(TSamidareEventStore, 6)
};
} // namespace art
#endif
