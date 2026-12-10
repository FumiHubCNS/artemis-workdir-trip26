#include "TSamidareEventStore.h"
#include "TSamidareMap.h"
#include "TSamidareMultiFileReader.h"
#include "TSamidareRawDataFadc.h"
#include "TSamidareEventInfo.h"
#include "TClonesArray.h"
#include "TEventHeader.h"
#include "TObjArray.h"
#include "TSegmentedData.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>
#include <glob.h>

using art::TSamidareEventStore;
ClassImp(TSamidareEventStore)

TSamidareEventStore::TSamidareEventStore()
{
   RegisterProcessorParameter("InputFiles", "Simultaneous board captures, read one chunk per file per round",
                              fFileName, StringVec_t{});
   RegisterProcessorParameter("MapConfig", "SAMIDARE map config for automatic board IDs",
                              fMapConfig, TString("conf/mapper.conf"));
   RegisterProcessorParameter("InputBoardIDs", "Legacy override: unique 16-bit SegID per input file",
                              fBoardID, IntVec_t{});
   RegisterOutputCollection("SegmentedData", "Output segmented data", fNameSegmented,
                            TString("segdata"), &fSegmentedData, "art::TSegmentedData");
   RegisterOutputCollection("EventHeaderName", "Anchor timestamp and zero-based event number",
                            fNameEventHeader, TString("eventheader"), &fEventHeader, TEventHeader::Class_Name());
   RegisterOutputCollection("Waveforms", "Internal FADC waveforms for mapping to TCatPulseShape",
                            fNameWaveforms, TString("waveforms"));
   RegisterOptionalParameter("StoreWaveforms", "Persist the intermediate FADC branch",
                             fStoreWaveforms, kFALSE);
   RegisterOutputCollection("EventInfo", "Per-board coverage, quality and anchor input index",
                            fNameEventInfo, TString("samidareEventInfo"), &fEventInfo, "art::TSamidareEventInfo");
   RegisterOptionalParameter("BuildEvents", "Match waveforms across all input boards", fBuildEvents, kTRUE);
   RegisterOptionalParameter("EarliestAnchor", "Anchor on earliest pending timestamp instead of first arrival", fEarliestAnchor, kFALSE);
   RegisterOptionalParameter("EventWindow", "Legacy fallback for EventWindowAfter (DAQ ticks)",
                             fEventWindow, static_cast<Long_t>(0));
   RegisterOptionalParameter("EventWindowBefore", "Inclusive backward window from selected anchor, in DAQ ticks",
                             fEventWindowBefore, static_cast<Long_t>(0));
   RegisterOptionalParameter("EventWindowAfter", "Inclusive forward window; -1 uses legacy EventWindow",
                             fEventWindowAfter, static_cast<Long_t>(-1));
   RegisterOptionalParameter("ExpectedChipMask", "Expected chips on EACH input board (bits 0..7)",
                             fExpectedChipMask, 0xf);
   RegisterOptionalParameter("MaxBufferedWaveforms", "Pending chip-waveform limit; overflow stops with an error",
                             fMaxBufferedWaveforms, 4096);
   RegisterOptionalParameter("DecoderVersion", "Samidare raw format version", fDecoderVersion, 1);
   RegisterOptionalParameter("ReadChunkBytes", "Bytes per file per round", fReadChunkBytes, 64 * 1024);
   RegisterOptionalParameter("StartupResetScanBytes", "Maximum startup reset prescan bytes per file",
                             fStartupResetScanBytes, 1024 * 1024);
   RegisterOptionalParameter("MaxWorkers", "Maximum simultaneous read/decode workers per process",
                             fMaxWorkers, 1);
   RegisterOptionalParameter("MaxInputFiles", "Limit open files and per-file waveform memory",
                             fMaxInputFiles, 128);
   RegisterOptionalParameter("ReadRoundPauseMs", "Sleep between complete file rounds to reduce CPU and I/O load",
                             fReadRoundPauseMs, 0);
}

TSamidareEventStore::~TSamidareEventStore()
{
   delete fChannelWaveforms;
}

void TSamidareEventStore::Init(TEventCollection *col)
{
   try {
      StringVec_t expanded;
      for (const auto &file : fFileName) {
         if (std::string(file.Data()).find_first_of("*?[") == std::string::npos) {
            expanded.push_back(file);
            continue;
         }
         glob_t matches{};
         const auto result = glob(file.Data(), 0, nullptr, &matches);
         if (result != 0) {
            globfree(&matches);
            throw std::invalid_argument("Cannot expand InputFiles pattern: " + std::string(file.Data()));
         }
         for (std::size_t i = 0; i < matches.gl_pathc; ++i) expanded.emplace_back(matches.gl_pathv[i]);
         globfree(&matches);
      }
      fFileName = std::move(expanded);
      if (fFileName.empty()) throw std::invalid_argument("InputFiles is empty");
      if (fMaxInputFiles <= 0 || fFileName.size() > static_cast<std::size_t>(fMaxInputFiles))
         throw std::invalid_argument("InputFiles exceeds MaxInputFiles (must be positive)");
      if (fBoardID.empty()) {
         const samidare::TSamidareMap mapping(fMapConfig.Data());
         for (const auto &file : fFileName) {
            const auto id = samidare::BoardIDFromPath(file.Data());
            fHardwareBoardIDs.push_back(id);
            fBoardID.push_back(mapping.Segment(id));
            Info("Init", "%s: board=%llu SegID=%d", file.Data(),
                 static_cast<unsigned long long>(id), fBoardID.back());
         }
      }
      if (fBoardID.size() != fFileName.size())
         throw std::invalid_argument("Provide one unique InputBoardIDs entry per InputFiles entry");
      std::set<int> uniqueBoards;
      std::vector<std::uint16_t> boards;
      std::vector<std::string> paths;
      for (std::size_t i = 0; i < fBoardID.size(); ++i) {
         if (fBoardID[i] < 0 || fBoardID[i] > 0xffff || !uniqueBoards.insert(fBoardID[i]).second)
            throw std::invalid_argument("InputBoardIDs must be unique and in 0..65535");
         boards.push_back(static_cast<std::uint16_t>(fBoardID[i]));
         paths.emplace_back(fFileName[i].Data());
      }
      if (fDecoderVersion != 1) throw std::invalid_argument("Only DecoderVersion=1 is supported");
      if (fStartupResetScanBytes <= 0)
         throw std::invalid_argument("StartupResetScanBytes must be positive");
      if (fReadChunkBytes <= 0 || fMaxWorkers <= 0 || fReadRoundPauseMs < 0)
         throw std::invalid_argument("ReadChunkBytes/MaxWorkers must be positive; ReadRoundPauseMs nonnegative");
      if (fEventWindow < 0 || fEventWindowBefore < 0 || fEventWindowAfter < -1 ||
          fExpectedChipMask <= 0 || fExpectedChipMask > 0xff || fMaxBufferedWaveforms <= 0)
         throw std::invalid_argument("Invalid event windows, ExpectedChipMask (1..255) or MaxBufferedWaveforms");
      fEventBuilder.Reset(fEventWindowBefore, fEventWindowAfter < 0 ? fEventWindow : fEventWindowAfter,
                          fExpectedChipMask, fMaxBufferedWaveforms, boards, fEarliestAnchor);
      fWaveformBuilder.Reset();
      fUnbuilt.clear();
      fEmittedEvents = fMissingStartGroups = fDecodedBlocks = fRejectedBlocks = fDroppedBytes = 0;
      fInputPaths = paths;
      fInputBoards = boards;
      fResetEpochs = samidare::TSamidareResetEpochs{};
      if (fBuildEvents) {
         Info("Init", "Scanning first %d bytes per file for startup reset boundaries; sources without a regression are treated as post-reset",
              fStartupResetScanBytes);
         samidare::TSamidareMultiFileReader scan(paths, boards, fReadChunkBytes, fMaxWorkers,
                                                0, fStartupResetScanBytes);
         while (true) {
            const auto batches = scan.NextBatch();
            if (batches.empty()) break;
            for (const auto &batch : batches)
               for (const auto &block : batch.blocks) fResetEpochs.Scan(block);
         }
      }
      fResetEpoch = fBuildEvents && fResetEpochs.HasReset() ? 0 : 1;
      StartEpoch();
      delete fChannelWaveforms;
      fChannelWaveforms = new TClonesArray("art::TSamidareRawDataFadc");
      col->Add(fNameWaveforms, fChannelWaveforms, fOutputIsTransparent || !fStoreWaveforms);
      fEventHeader->SetEventNumber(0);
      fEventHeader->SetEventNumberTotal(0);
      Info("Init", "%zu inputs; workers=%d chunk=%d bytes; event window=[-%ld,+%ld] ticks",
           paths.size(), fMaxWorkers, fReadChunkBytes, fEventWindowBefore,
           fEventWindowAfter < 0 ? fEventWindow : fEventWindowAfter);
   } catch (const std::exception &error) {
      SetStateError(error.what());
   }
}

void TSamidareEventStore::QueueCompletedWaveforms()
{
   samidare::TWaveformGroup wave;
   while (fWaveformBuilder.Pop(wave)) {
      if (fBuildEvents) {
         if (!wave.HasStart()) { ++fMissingStartGroups; continue; }
         fEventBuilder.Push(std::move(wave));
      } else {
         if (fUnbuilt.size() >= static_cast<std::size_t>(fMaxBufferedWaveforms))
            throw std::runtime_error("MaxBufferedWaveforms exceeded; reduce ReadChunkBytes");
         fUnbuilt.push_back(std::move(wave));
      }
   }
}

void TSamidareEventStore::StartEpoch()
{
   Info("StartEpoch", "Processing reset epoch %u", fResetEpoch);
   fReader = std::make_unique<samidare::TSamidareMultiFileReader>(
      fInputPaths, fInputBoards, fReadChunkBytes, fMaxWorkers, fReadRoundPauseMs);
   fResetEpochs.Rewind();
   fWaveformBuilder.Reset();
   fEventBuilder.Reset(fEventWindowBefore, fEventWindowAfter < 0 ? fEventWindow : fEventWindowAfter,
                       fExpectedChipMask, fMaxBufferedWaveforms, fInputBoards, fEarliestAnchor);
   if (fBuildEvents && fResetEpoch == 0)
      for (auto board : fInputBoards)
         for (unsigned chip = 0; chip < 8; ++chip) {
            const samidare::TSourceKey key{board, static_cast<std::uint8_t>(chip)};
            if (!fResetEpochs.HasReset(key)) fEventBuilder.FinishSource(key);
         }
}

bool TSamidareEventStore::ReadNextBatch()
{
   const auto batches = fReader->NextBatch(fBuildEvents ? fEventBuilder.WaitingBoards() : std::vector<std::uint16_t>{});
   if (batches.empty()) {
      // Process drains all pending events before requesting another batch.
      if (fBuildEvents && fResetEpoch == 0) {
         fResetEpoch = 1;
         StartEpoch();
         return true;
      }
      return false;
   }
   for (const auto &batch : batches) {
      // Each accepted block belongs to one epoch; count parser diagnostics once.
      if (fResetEpoch == 1) {
         fRejectedBlocks += batch.rejected;
         fDroppedBytes += batch.droppedBytes;
      }
      for (const auto &block : batch.blocks) {
         if (fBuildEvents && fResetEpochs.Epoch(block) != fResetEpoch) {
            if (fResetEpoch == 0) {
               const samidare::TSourceKey key{block.boardId, block.chip};
               fWaveformBuilder.FlushSource(key);
               QueueCompletedWaveforms();
               fEventBuilder.FinishSource(key);
            }
            continue;
         }
         ++fDecodedBlocks;
         if (block.chip >= 8) throw std::runtime_error("V1 chip ID outside supported range 0..7");
         if (fBuildEvents) fEventBuilder.Observe(block);
         fWaveformBuilder.Push(block);
         QueueCompletedWaveforms();
      }
      if (batch.finished) {
         const auto board = static_cast<std::uint16_t>(fBoardID[batch.fileIndex]);
         fWaveformBuilder.FlushBoard(board);
         QueueCompletedWaveforms();
         fEventBuilder.FinishBoard(board);
      }
   }
   return true;
}

void TSamidareEventStore::EmitCompletedWaveform(const samidare::TWaveformGroup &waveform)
{
   for (const auto &adc : waveform.adc) {
      if (adc.size() != waveform.sampleNumbers.size() || adc.size() != waveform.timestamps.size())
         throw std::invalid_argument("Samidare waveform: inconsistent sample counts");
      if (adc.size() > 256) throw std::length_error("Samidare waveform: exceeds 256 samples");
   }
   TObjArray *seg = fSegmentedData->FindSegmentByID(waveform.key.boardId);
   if (!seg) seg = fSegmentedData->NewSegment(waveform.key.boardId);
   for (std::size_t ch = 0; ch < samidare::kNumChannels; ++ch) {
      auto *channel = static_cast<TSamidareRawDataFadc *>(
         fChannelWaveforms->ConstructedAt(fChannelWaveforms->GetEntriesFast()));
      channel->Clear();
      channel->SetSegInfo(waveform.key.boardId, waveform.key.chip, static_cast<Int_t>(ch));
      channel->SetFadcInfo64(waveform.timestamps.empty() ? 0 : waveform.timestamps.front(), 0, waveform.quality);
      const auto &adc = waveform.adc.at(ch);
      for (std::size_t i = 0; i < adc.size(); ++i) {
         channel->Add(adc[i]);
         channel->GetClock()[i] = waveform.sampleNumbers.at(i);
      }
      seg->Add(channel);
   }
}

void TSamidareEventStore::EmitEvent(const samidare::TWaveformEvent &event)
{
   for (const auto &wave : event.waveforms) EmitCompletedWaveform(wave);
   fEventHeader->SetTimestamp(event.timestamp);
   if (fEmittedEvents) fEventHeader->IncrementEventNumber();
   fEventInfo->eventNumber = fEmittedEvents;
   fEventInfo->timestamp = event.timestamp;
   const auto anchorBoard = event.waveforms.front().key.boardId;
   fEventInfo->inputFileIndex = std::find(fBoardID.begin(), fBoardID.end(), anchorBoard) - fBoardID.begin();
   fEventInfo->boardId = anchorBoard;
   fEventInfo->hardwareBoardIds = fHardwareBoardIDs;
   fEventInfo->chipMask = event.chipMask;
   fEventInfo->missingChipMask = 0;
   for (auto board : fBoardID) {
      unsigned mask = 0;
      for (const auto &wave : event.waveforms)
         if (wave.key.boardId == board) mask |= 1u << wave.key.chip;
      fEventInfo->boardIds.push_back(board);
      fEventInfo->boardChipMasks.push_back(mask);
      const unsigned missing = static_cast<unsigned>(fExpectedChipMask) & ~mask;
      fEventInfo->boardMissingChipMasks.push_back(missing);
      fEventInfo->missingChipMask |= missing;
   }
   fEventInfo->quality = event.quality;
   fEventInfo->complete = fEventInfo->missingChipMask == 0;
   fEventInfo->ambiguous = event.ambiguous;
   fEventInfo->built = fBuildEvents;
   fEventInfo->resetEpoch = fBuildEvents ? static_cast<Int_t>(fResetEpoch) : -1;
   ++fEmittedEvents;
}

void TSamidareEventStore::Process()
{
   if (IsError() || !fReader) { SetStopEvent(); SetStopLoop(); return; }
   fSegmentedData->Clear("C");
   fChannelWaveforms->Clear("C");
   *fEventInfo = TSamidareEventInfo{};
   try {
      while (true) {
         samidare::TWaveformEvent event;
         if (fBuildEvents && fEventBuilder.Pop(event)) {
            EmitEvent(event);
            return;
         }
         if (!fBuildEvents && !fUnbuilt.empty()) {
            auto wave = std::move(fUnbuilt.front());
            fUnbuilt.pop_front();
            event.timestamp = wave.timestamps.front();
            event.chipMask = 1u << wave.key.chip;
            event.quality = wave.quality;
            event.waveforms.push_back(std::move(wave));
            EmitEvent(event);
            return;
         }
         if (!ReadNextBatch()) break;
      }
   } catch (const std::exception &error) {
      SetStateError(error.what());
   }
   if (IsError()) Error("Process", "%s", GetErrorMessage());
   else Info("Process", "end of input: decoded=%llu rejected=%llu dropped_bytes=%llu entries=%llu missing_start_groups=%llu",
             static_cast<unsigned long long>(fDecodedBlocks),
             static_cast<unsigned long long>(fRejectedBlocks),
             static_cast<unsigned long long>(fDroppedBytes),
             static_cast<unsigned long long>(fEmittedEvents),
             static_cast<unsigned long long>(fMissingStartGroups));
   fReader.reset();
   SetStopEvent();
   SetStopLoop();
   SetEndOfRun();
}
