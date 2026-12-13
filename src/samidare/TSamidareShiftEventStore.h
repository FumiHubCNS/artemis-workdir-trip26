#ifndef ART_TSAMIDARESHIFTEVENTSTORE_H
#define ART_TSAMIDARESHIFTEVENTSTORE_H
#include "IEventStore.h"
#include "TProcessor.h"
#include "TSamidareStreamingEventBuilder.h"
#include <chrono>
#include <memory>
namespace art {
class TEventHeader;
class TSamidareEventInfo;
class TSegmentedData;
namespace samidare { class TSamidareShiftReader; class TSamidareMap; }

// Independent, temporary file-following processor. Never subclasses the offline store.
class TSamidareShiftEventStore : public TProcessor, public IEventStore {
public:
   TSamidareShiftEventStore();
   ~TSamidareShiftEventStore() override;
   void Init(TEventCollection *col) override;
   void PreLoop() override;
   void Process() override;
   void RequestFinish(); // Freeze file sizes, drain once, then signal EndOfRun.
   Int_t GetRunNumber() const override { return 0; }
   const char *GetRunName() const override { return fRunName.Data(); }
   ULong64_t GetEntries() const { return fEmitted; }
   bool IsWaiting() const { return fWaiting && !fClosing; }
   static TSamidareShiftEventStore *Current() { return fgCurrent; }
private:
   Bool_t fEarliestAnchor = kFALSE;
   static TSamidareShiftEventStore *fgCurrent; //!
   void Discover();
   void QueueWaves();
   void Emit(const samidare::TWaveformEvent &event);
   TString fDirectory, fRunName, fMapConfig, fAnalysisMode;
   StringVec_t fExpectedBoards, fExcludedBoards;
   std::set<std::uint64_t> fExcludedHardware; //!
   Int_t fChunkBytes, fMask, fMaxBuffered, fSliceMs;
   Long_t fBefore, fAfter;
   Bool_t fStoreWaveforms;
   TString fSegmentName, fHeaderName, fWaveName, fInfoName;
   TSegmentedData *fSegmented = nullptr; //!
   TEventHeader *fHeader = nullptr; //!
   TClonesArray *fWaves = nullptr; //!
   TSamidareEventInfo *fInfo = nullptr; //!
   std::unique_ptr<samidare::TSamidareMap> fMap; //!
   std::unique_ptr<samidare::TSamidareShiftReader> fReader; //!
   std::vector<ULong64_t> fHardware; //!
   std::vector<std::uint16_t> fBoards; //!
   samidare::TSamidareWaveformBuilder fWaveBuilder; //!
   samidare::TSamidareStreamingEventBuilder fEventBuilder; //!
   std::chrono::steady_clock::time_point fDeadline; //!
   ULong64_t fEmitted = 0, fDropped = 0, fRejected = 0, fMissingStart = 0; //!
   bool fClosing = false, fFinished = false, fWaiting = false; //!
   ClassDefOverride(TSamidareShiftEventStore, 4)
};
}
#endif
