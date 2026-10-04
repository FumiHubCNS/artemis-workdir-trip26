#ifndef ART_TSAMIDAREEVENTSTORE_H
#define ART_TSAMIDAREEVENTSTORE_H

#include "IEventStore.h"
#include "TProcessor.h"

#include "TSamidareBlock.h"
#include "TSamidareStreamParser.h"
#include "TSamidareWaveformBuilder.h"
#include "TSamidareStreamingEventBuilder.h"

#include <array>
#include <cstdint>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <vector>

namespace art {
class TEventHeader;
class TSamidareEventInfo;
class TSegmentedData;
namespace samidare { class ISamidareDecoder; }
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
   bool OpenNextInputFile();
   bool ReadMoreBytes();
   bool ReadNextDecodedBlock(samidare::TSamidareBlock &block);

   void EmitCompletedWaveform(const samidare::TWaveformGroup &waveform);
   void EmitEvent(const samidare::TWaveformEvent &event);
   void ResetFileBuilders();

   Int_t BuildSegmentID(std::uint16_t boardId) const;

private:
   StringVec_t fFileName;
   IntVec_t fBoardID;
   TString fNameSegmented;
   TString fNameEventHeader;
   TString fNameWaveforms;
   TClonesArray *fChannelWaveforms = nullptr; //!
   Int_t fDecoderVersion;
   Int_t fReadChunkBytes;
   Int_t fDevicePrefix;
   Bool_t fBuildEvents;
   Long_t fEventWindow;
   Int_t fExpectedChipMask;
   Int_t fMaxBufferedWaveforms;
   TString fNameEventInfo;
   TSamidareEventInfo *fEventInfo = nullptr; //!

   TSegmentedData *fSegmentedData = nullptr; //!
   TEventHeader *fEventHeader = nullptr; //!
   TClonesArray *fData = nullptr; //!

   std::unique_ptr<samidare::ISamidareDecoder> fDecoder; //!
   samidare::TSamidareStreamParser fStreamParser; //!

   std::size_t fCurrentFileIndex = 0; //!
   std::ifstream fInput; //!
   std::uint16_t fCurrentBoardID = 0; //!

   samidare::TSamidareWaveformBuilder fWaveformBuilder; //!
   samidare::TSamidareStreamingEventBuilder fEventBuilder; //!

   bool fAllInputFinished = false; //!
   bool fFileFinished = false; //!
   std::uint64_t fEmittedEvents = 0; //!
   std::uint64_t fMissingStartGroups = 0; //!

   std::uint64_t fDecodedBlocks = 0; //!
   std::uint64_t fRejectedBlocks = 0; //!

   ClassDefOverride(TSamidareEventStore, 1)
};

} // namespace art

#endif
