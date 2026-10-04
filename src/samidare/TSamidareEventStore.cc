#include "TSamidareEventStore.h"

#include "ISamidareDecoder.h"
#include "TSamidareDecoderV1.h"
#include "TSamidareWaveform.h"
#include "TSamidareEventInfo.h"

#include "TClonesArray.h"
#include "TEventHeader.h"
#include "TObjArray.h"
#include "TRawDataFadc.h"
#include "TSegmentInfo.h"
#include "TSegmentedData.h"

#include <utility>

using art::TSamidareEventStore;

ClassImp(TSamidareEventStore)

TSamidareEventStore::TSamidareEventStore()
   : fStreamParser(samidare::kBlockBytes)
{
   StringVec_t files;
   IntVec_t boardIds;

   RegisterProcessorParameter(
      "InputFiles",
      "Independent binary captures (waveforms do not span files). InputBoardIDs uses the same order.",
      fFileName, files);

   RegisterProcessorParameter(
      "InputBoardIDs",
      "16-bit board IDs, e.g. 0xdc0a. One ID per InputFiles entry.",
      fBoardID, boardIds);

   RegisterOutputCollection(
      "SegmentedData", "Output segmented data",
      fNameSegmented, TString("segdata"),
      &fSegmentedData, "art::TSegmentedData");

   RegisterOutputCollection(
      "EventHeaderName",
      "Event timestamp and zero-based event number (BuildEvents mode).",
      fNameEventHeader, TString("eventheader"),
      &fEventHeader, TEventHeader::Class_Name());

   RegisterOutputCollection(
      "Waveforms", "Persistent channel waveforms with full timestamps and sample numbers",
      fNameWaveforms, TString("waveforms"), &fChannelWaveforms,
      "TClonesArray", "art::TSamidareWaveform");

   RegisterOutputCollection(
      "EventInfo", "Event matching diagnostics and input capture index",
      fNameEventInfo, TString("samidareEventInfo"), &fEventInfo,
      "art::TSamidareEventInfo");
   RegisterOptionalParameter("BuildEvents", "Match chip waveforms into timestamp events",
                             fBuildEvents, kTRUE);
   RegisterOptionalParameter("EventWindow", "Inclusive start-time matching window in DAQ ticks",
                             fEventWindow, static_cast<Long_t>(0));
   RegisterOptionalParameter("ExpectedChipMask", "Expected chips (bits 0..7)",
                             fExpectedChipMask, 0xf);
   RegisterOptionalParameter("MaxBufferedWaveforms", "Pending chip waveform limit; overflow stops the run",
                             fMaxBufferedWaveforms, 4096);

   RegisterOptionalParameter(
      "DecoderVersion", "Samidare raw format version",
      fDecoderVersion, 1);

   RegisterOptionalParameter(
      "ReadChunkBytes", "Read size used to feed the stream parser",
      fReadChunkBytes, 64 * 1024);

   RegisterOptionalParameter(
      "DevicePrefix",
      "Upper 8 bits used when packing a 16-bit board ID into SegID",
      fDevicePrefix, 0x0d);

   fData = new TClonesArray(TRawDataFadc::Class_Name());
}

TSamidareEventStore::~TSamidareEventStore()
{
   if (fInput.is_open()) fInput.close();
   delete fData;
}

void TSamidareEventStore::Init(TEventCollection *)
{
   if (fFileName.empty()) {
      SetStateError("InputFiles is empty");
      return;
   }

   if (fBoardID.size() != fFileName.size()) {
      SetStateError(Form("InputBoardIDs size (%zu) must equal InputFiles size (%zu)",
                         fBoardID.size(), fFileName.size()));
      return;
   }

   for (std::size_t i = 0; i < fBoardID.size(); ++i) {
      if (fBoardID[i] < 0 || fBoardID[i] > 0xffff) {
         SetStateError(Form("InputBoardIDs[%zu]=%d is outside 16-bit range",
                            i, fBoardID[i]));
         return;
      }
   }

   if (fReadChunkBytes <= 0) {
      SetStateError("ReadChunkBytes must be positive");
      return;
   }

   if (fDevicePrefix < 0 || fDevicePrefix > 0xff) {
      SetStateError("DevicePrefix must be in range 0x00..0xff");
      return;
   }

   if (fEventWindow < 0 || fExpectedChipMask <= 0 || fExpectedChipMask > 0xff ||
       fMaxBufferedWaveforms <= 0) {
      SetStateError("EventWindow must be nonnegative, ExpectedChipMask in 1..255 and MaxBufferedWaveforms positive");
      return;
   }

   switch (fDecoderVersion) {
   case 1:
      fDecoder.reset(new samidare::TSamidareDecoderV1);
      break;
   default:
      SetStateError(Form("Unsupported DecoderVersion=%d", fDecoderVersion));
      return;
   }

   fStreamParser = samidare::TSamidareStreamParser(fDecoder->BlockSize());
   fCurrentFileIndex = 0;
   fAllInputFinished = false;
   fFileFinished = false;
   fEmittedEvents = 0;
   fMissingStartGroups = 0;
   fDecodedBlocks = 0;
   fRejectedBlocks = 0;

   ResetFileBuilders();

   // First built event is numbered zero.
   fEventHeader->SetEventNumber(0);
   fEventHeader->SetEventNumberTotal(0);

   if (!OpenNextInputFile())
      SetStateError("Could not open the first input file");
}

bool TSamidareEventStore::OpenNextInputFile()
{
   if (fInput.is_open()) fInput.close();

   while (fCurrentFileIndex < fFileName.size()) {
      const TString name = fFileName[fCurrentFileIndex];
      fCurrentBoardID = static_cast<std::uint16_t>(fBoardID[fCurrentFileIndex]);
      ++fCurrentFileIndex;

      fInput.clear();
      fInput.open(name.Data(), std::ios::in | std::ios::binary);

      if (fInput.is_open()) {
         Info("OpenNextInputFile", "open %s (board=0x%04x)",
              name.Data(), static_cast<unsigned>(fCurrentBoardID));
         return true;
      }

      SetStateError(Form("Cannot open input file %s", name.Data()));
      fAllInputFinished = true;
      fStreamParser.SetEndOfInput();
      return false;
   }

   fAllInputFinished = true;
   fStreamParser.SetEndOfInput(true);
   return false;
}

bool TSamidareEventStore::ReadMoreBytes()
{
   if (fAllInputFinished) return false;

   std::vector<std::uint8_t> buffer(static_cast<std::size_t>(fReadChunkBytes));

   while (true) {
      if (!fInput.is_open() && !OpenNextInputFile()) return false;

      fInput.read(reinterpret_cast<char *>(buffer.data()),
                  static_cast<std::streamsize>(buffer.size()));
      const std::streamsize nRead = fInput.gcount();

      if (fInput.bad() || (fInput.fail() && !fInput.eof())) {
         SetStateError("Error reading SAMIDARE input");
         fAllInputFinished = true;
         fStreamParser.SetEndOfInput();
         return false;
      }

      if (nRead > 0) {
         fStreamParser.Feed(buffer.data(), static_cast<std::size_t>(nRead));
         return true;
      }

      fStreamParser.SetEndOfInput();
      return false;
   }
}

bool TSamidareEventStore::ReadNextDecodedBlock(samidare::TSamidareBlock &block)
{
   std::vector<std::uint8_t> raw;

   while (true) {
      const auto pop = fStreamParser.Pop(raw);

      if (pop == samidare::TSamidareStreamParser::EPopResult::kFrame) {
         const auto status = fDecoder->Decode(raw.data(), raw.size(), block);
         if (status != samidare::EDecodeStatus::kOk) {
            ++fRejectedBlocks;
            if (fVerboseLevel > 1)
               Warning("ReadNextDecodedBlock", "decoder rejected block: %s",
                       samidare::DecodeStatusName(status));
            continue;
         }

         block.boardId = fCurrentBoardID;
         ++fDecodedBlocks;
         return true;
      }

      if (pop == samidare::TSamidareStreamParser::EPopResult::kEndOfInput) {
         Info("ReadNextDecodedBlock", "file parser: corrupt=%llu dropped_bytes=%llu",
              static_cast<unsigned long long>(fStreamParser.CorruptCandidates()),
              static_cast<unsigned long long>(fStreamParser.DroppedBytes()));
         return false;
      }

      // kNeedMoreData
      ReadMoreBytes();
   }
}

Int_t TSamidareEventStore::BuildSegmentID(std::uint16_t boardId) const
{
   // Preserve all 16 board-ID bits in the standard SegID fields:
   //   device[11:4] = DevicePrefix
   //   device[3:0]  = boardId[15:12]
   //   fp[5:0]      = boardId[11:6]
   //   module[5:0]  = boardId[5:0]
   // geo is used for chip and ch for channel.
   const Int_t dev = ((fDevicePrefix & 0xff) << 4) | ((boardId >> 12) & 0x0f);
   const Int_t fp = (boardId >> 6) & 0x3f;
   const Int_t mod = boardId & 0x3f;
   return TSegmentInfo::SegID::Build(dev, fp, mod, 0);
}

void TSamidareEventStore::EmitCompletedWaveform(
   const samidare::TWaveformGroup &waveform)
{
   const Int_t segid = BuildSegmentID(waveform.key.boardId);

   TObjArray *seg = fSegmentedData->FindSegmentByID(segid);
   if (!seg) seg = fSegmentedData->NewSegment(segid);

   for (std::size_t ch = 0; ch < samidare::kNumChannels; ++ch) {
      auto *channel = static_cast<TSamidareWaveform *>(
         fChannelWaveforms->ConstructedAt(fChannelWaveforms->GetEntriesFast()));
      channel->Assign(waveform, ch);
      TRawDataFadc *data = static_cast<TRawDataFadc *>(
         fData->ConstructedAt(fData->GetEntriesFast()));
      data->Clear("C");

      data->SetSegInfo(seg->GetUniqueID(),
                       static_cast<Int_t>(waveform.key.chip),
                       static_cast<Int_t>(ch));

      // Compatibility output; full timestamps are in Waveforms.
      data->SetFadcInfo(
         static_cast<UInt_t>(waveform.timestamps.front() & 0xffffffffULL), 0, 0);

      for (const std::uint16_t adc : waveform.adc[ch])
         data->Add(static_cast<Int_t>(adc));

      for (std::size_t i = 0; i < waveform.sampleNumbers.size(); ++i)
         data->GetClock()[i] = waveform.sampleNumbers[i];
      seg->Add(data);
   }


}

void TSamidareEventStore::ResetFileBuilders()
{
   fWaveformBuilder.Reset();
   fEventBuilder.Reset(static_cast<std::uint64_t>(fEventWindow),
                       static_cast<unsigned>(fExpectedChipMask),
                       static_cast<std::size_t>(fMaxBufferedWaveforms));
   fFileFinished = false;
}

void TSamidareEventStore::EmitEvent(const samidare::TWaveformEvent &event)
{
   for (const auto &wave : event.waveforms) EmitCompletedWaveform(wave);
   fEventHeader->SetTimestamp(event.timestamp);
   if (fBuildEvents && fEmittedEvents) fEventHeader->IncrementEventNumber();
   fEventInfo->eventNumber = fBuildEvents ? fEmittedEvents : 0;
   fEventInfo->timestamp = event.timestamp;
   fEventInfo->inputFileIndex = static_cast<UInt_t>(fCurrentFileIndex - 1);
   fEventInfo->boardId = fCurrentBoardID;
   fEventInfo->chipMask = event.chipMask;
   fEventInfo->missingChipMask = static_cast<unsigned>(fExpectedChipMask) & ~event.chipMask;
   fEventInfo->quality = event.quality;
   fEventInfo->complete = event.chipMask == static_cast<unsigned>(fExpectedChipMask);
   fEventInfo->ambiguous = event.ambiguous;
   fEventInfo->built = fBuildEvents;
   ++fEmittedEvents;
}

void TSamidareEventStore::Process()
{
   fSegmentedData->Clear("C");
   fData->Clear("C");
   fChannelWaveforms->Clear("C");
   *fEventInfo = TSamidareEventInfo{};
   try {
      while (!IsError()) {
         samidare::TWaveformGroup waveform;
         while (fWaveformBuilder.Pop(waveform)) {
            if (!fBuildEvents) {
               samidare::TWaveformEvent event;
               event.timestamp = waveform.timestamps.front();
               event.chipMask = waveform.key.chip < 8 ? 1u << waveform.key.chip : 0;
               event.quality = waveform.quality;
               event.waveforms.push_back(std::move(waveform));
               EmitEvent(event);
               return;
            }
            if (!waveform.HasStart()) { ++fMissingStartGroups; continue; }
            fEventBuilder.Push(std::move(waveform));
         }
         if (fBuildEvents) {
            if (fFileFinished) fEventBuilder.Finish();
            samidare::TWaveformEvent event;
            if (fEventBuilder.Pop(event)) {
               EmitEvent(event);
               return;
            }
         }
         if (fFileFinished) {
            if (!OpenNextInputFile()) break;
            fStreamParser.Reset();
            ResetFileBuilders();
         }
         samidare::TSamidareBlock block;
         if (ReadNextDecodedBlock(block)) {
            if (fBuildEvents) fEventBuilder.Observe(block);
            fWaveformBuilder.Push(block);
         } else {
            if (IsError()) break;
            fWaveformBuilder.Flush();
            fFileFinished = true;
         }
      }
   } catch (const std::exception &error) {
      SetStateError(error.what());
   }
   if (IsError()) Error("Process", "%s", GetErrorMessage());
   else Info("Process", "end of input: decoded=%llu rejected=%llu entries=%llu missing_start_groups=%llu",
             static_cast<unsigned long long>(fDecodedBlocks),
             static_cast<unsigned long long>(fRejectedBlocks),
             static_cast<unsigned long long>(fEmittedEvents),
             static_cast<unsigned long long>(fMissingStartGroups));
   SetStopEvent();
   SetStopLoop();
   SetEndOfRun();
}
