#include "TSamidareShiftEventStore.h"
#include "TSamidareShiftReader.h"
#include "TSamidareRawDataFadc.h"
#include "TSamidareEventInfo.h"
#include "TEventHeader.h"
#include "TSegmentedData.h"
#include "TObjArray.h"
#include <set>

using art::TSamidareShiftEventStore;
ClassImp(TSamidareShiftEventStore)
TSamidareShiftEventStore *TSamidareShiftEventStore::fgCurrent = nullptr;

TSamidareShiftEventStore::TSamidareShiftEventStore()
{
   RegisterProcessorParameter("InputDirectory", "Directory containing RunName_board.bin", fDirectory, TString("rawdata"));
   RegisterProcessorParameter("RunName", "Full filename prefix before the final board ID", fRunName, TString(""));
   RegisterProcessorParameter("MapConfig", "Hardware board mapping", fMapConfig, TString("conf/mapper.conf"));
   RegisterOptionalParameter("ExpectedBoards", "Hex board IDs; empty means all boards in MapConfig", fExpectedBoards, StringVec_t{});
   RegisterOptionalParameter("ExcludedBoards", "Hex board IDs to ignore, including existing files", fExcludedBoards, StringVec_t{});
   RegisterOptionalParameter("AnalysisMode", "strict: wait for all sources; available: analyze completed waveforms as read", fAnalysisMode, TString("strict"));
   RegisterOptionalParameter("ExpectedChipMask", "Expected chips per board", fMask, 15);
   RegisterOptionalParameter("EarliestAnchor", "Anchor on earliest pending timestamp instead of first arrival", fEarliestAnchor, kFALSE);
   RegisterOptionalParameter("ReadChunkBytes", "Read bound per input step", fChunkBytes, 65536);
   RegisterOptionalParameter("MaxBufferedWaveforms", "Pending waveform limit", fMaxBuffered, 32768);
   RegisterOptionalParameter("SliceMs", "Yield to ROOT between bounded slices", fSliceMs, 100);
   RegisterOptionalParameter("EventWindowBefore", "Backward DAQ ticks", fBefore, Long_t(1));
   RegisterOptionalParameter("EventWindowAfter", "Forward DAQ ticks", fAfter, Long_t(1));
   RegisterOptionalParameter("StoreWaveforms", "Persist intermediate FADC waveforms", fStoreWaveforms, kFALSE);
   RegisterOutputCollection("SegmentedData", "Segmented waveforms", fSegmentName, TString("segdata"), &fSegmented, "art::TSegmentedData");
   RegisterOutputCollection("EventHeaderName", "Event header", fHeaderName, TString("eventheader"), &fHeader, "art::TEventHeader");
   RegisterOutputCollection("Waveforms", "Internal waveforms", fWaveName, TString("waveforms"));
   RegisterOutputCollection("EventInfo", "Board coverage and quality", fInfoName, TString("samidareEventInfo"), &fInfo, "art::TSamidareEventInfo");
}
TSamidareShiftEventStore::~TSamidareShiftEventStore()
{
   if (fgCurrent == this) fgCurrent = nullptr;
   delete fWaves;
}

void TSamidareShiftEventStore::Init(TEventCollection *col)
{
   try {
      if (fgCurrent) throw std::runtime_error("Only one shift store may be active");
      fgCurrent = this;
      if (fAnalysisMode != "strict" && fAnalysisMode != "available")
         throw std::invalid_argument("AnalysisMode must be strict or available");
      if (fRunName.IsNull() || fChunkBytes <= 0 || fSliceMs <= 0 || fMaxBuffered <= 0 ||
          fMask <= 0 || fMask > 255 || fBefore < 0 || fAfter < 0)
         throw std::invalid_argument("Invalid shift processor parameters");
      fMap = std::make_unique<samidare::TSamidareMap>(fMapConfig.Data());
      for (const auto &text : fExcludedBoards) {
         const auto id = samidare::ParseBoardID(text.Data());
         fMap->Segment(id); // Reject unknown exclusions.
         fExcludedHardware.insert(id);
      }
      std::set<std::uint64_t> hardware;
      if (fExpectedBoards.empty()) for (const auto &entry : fMap->segments) hardware.insert(entry.first);
      else for (const auto &text : fExpectedBoards)
         if (!hardware.insert(samidare::ParseBoardID(text.Data())).second)
            throw std::invalid_argument("Duplicate ExpectedBoards entry");
      for (auto id : hardware) {
         if (fExcludedHardware.count(id)) continue;
         fHardware.push_back(id); fBoards.push_back(fMap->Segment(id));
      }
      if (fBoards.empty()) throw std::invalid_argument("No boards remain after exclusions");
      fEventBuilder.Reset(fBefore, fAfter, fMask, fMaxBuffered, fBoards, fEarliestAnchor);
      fReader = std::make_unique<samidare::TSamidareShiftReader>(fChunkBytes);
      Discover();
      fWaves = new TClonesArray("art::TSamidareRawDataFadc");
      col->Add(fWaveName, fWaves, fOutputIsTransparent || !fStoreWaveforms);
      fHeader->SetEventNumber(0); fHeader->SetEventNumberTotal(0);
      Info("Init", "Following %s/%s_<board>.bin; %zu expected boards; mode=%s", fDirectory.Data(), fRunName.Data(), fBoards.size(), fAnalysisMode.Data());
   } catch (const std::exception &error) { SetStateError(error.what()); }
}
void TSamidareShiftEventStore::Discover()
{
   const auto runs = samidare::ScanShiftRuns(fDirectory.Data());
   const auto run = runs.find(fRunName.Data());
   if (run == runs.end()) throw std::runtime_error("Run files disappeared: " + std::string(fRunName.Data()));
   for (const auto &file : run->second.files) {
      if (fExcludedHardware.count(file.first)) continue;
      if (std::find(fHardware.begin(), fHardware.end(), file.first) == fHardware.end())
         throw std::runtime_error("Unexpected board in run; configure ExpectedBoards/MapConfig: " + file.second);
      fReader->Add(file.second, fMap->Segment(file.first));
   }
}
void TSamidareShiftEventStore::PreLoop()
{
   fDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(fSliceMs);
   if (IsError() || fClosing) return;
   try { Discover(); }
   catch (const std::exception &error) { SetStateError(error.what()); }
}
void TSamidareShiftEventStore::RequestFinish()
{
   if (fClosing || IsError()) return;
   try {
      Discover(); fReader->Finish(); fClosing = true; fWaiting = false;
      Info("RequestFinish", "Draining frozen input sizes for %s", fRunName.Data());
   } catch (const std::exception &error) { SetStateError(error.what()); }
}
void TSamidareShiftEventStore::QueueWaves()
{
   samidare::TWaveformGroup wave;
   while (fWaveBuilder.Pop(wave)) {
      if (!wave.HasStart()) { ++fMissingStart; continue; }
      fEventBuilder.Push(std::move(wave));
   }
}
void TSamidareShiftEventStore::Emit(const samidare::TWaveformEvent &event)
{
   for (const auto &wave : event.waveforms) {
      TObjArray *segment = fSegmented->FindSegmentByID(wave.key.boardId);
      if (!segment) segment = fSegmented->NewSegment(wave.key.boardId);
      for (std::size_t ch = 0; ch < samidare::kNumChannels; ++ch) {
         auto *raw = static_cast<TSamidareRawDataFadc *>(fWaves->ConstructedAt(fWaves->GetEntriesFast()));
         raw->Clear();
         raw->SetSegInfo(wave.key.boardId, wave.key.chip, ch);
         raw->SetFadcInfo64(wave.timestamps.front(), 0, wave.quality);
         for (std::size_t i = 0; i < wave.adc[ch].size(); ++i) {
            raw->Add(wave.adc[ch][i]); raw->GetClock()[i] = wave.sampleNumbers.at(i);
         }
         segment->Add(raw);
      }
   }
   fHeader->SetTimestamp(event.timestamp);
   if (fEmitted) fHeader->IncrementEventNumber();
   fInfo->eventNumber = fEmitted++;
   fInfo->timestamp = event.timestamp;
   fInfo->boardId = event.waveforms.front().key.boardId;
   fInfo->inputFileIndex = std::find(fBoards.begin(), fBoards.end(), fInfo->boardId) - fBoards.begin();
   fInfo->hardwareBoardIds = fHardware;
   fInfo->chipMask = event.chipMask;
   for (auto board : fBoards) {
      unsigned mask = 0;
      for (const auto &wave : event.waveforms) if (wave.key.boardId == board) mask |= 1u << wave.key.chip;
      const auto missing = static_cast<unsigned>(fMask) & ~mask;
      fInfo->boardIds.push_back(board); fInfo->boardChipMasks.push_back(mask);
      fInfo->boardMissingChipMasks.push_back(missing); fInfo->missingChipMask |= missing;
   }
   fInfo->quality = event.quality;
   fInfo->complete = fInfo->missingChipMask == 0;
   fInfo->ambiguous = event.ambiguous;
   fInfo->built = true;
   // No full-file reset-epoch pre-scan in a live input.
   fInfo->resetEpoch = -1;
}
void TSamidareShiftEventStore::Process()
{
   fWaiting = false;
   fSegmented->Clear("C"); fWaves->Clear("C"); *fInfo = TSamidareEventInfo{};
   try {
      if (IsError()) throw std::runtime_error(GetErrorMessage());
      while (true) {
         if (std::chrono::steady_clock::now() >= fDeadline) break;
         samidare::TWaveformEvent event;
         if (fEventBuilder.Pop(event, fAnalysisMode == "strict")) { Emit(event); return; }
         if (fReader->Done()) {
            if (!fFinished) {
               fEventBuilder.Finish(); fFinished = true; continue;
            }
            Info("Process", "Run finished: entries=%llu dropped_bytes=%llu rejected=%llu missing_start=%llu",
                 fEmitted, fDropped, fRejected, fMissingStart);
            SetEndOfRun(); break;
         }
         const auto batch = fReader->Next(fAnalysisMode == "strict" ?
            fEventBuilder.WaitingBoards() : std::vector<std::uint16_t>{});
         fDropped += batch.dropped; fRejected += batch.rejected;
         for (const auto &block : batch.blocks) {
            fEventBuilder.Observe(block);
            fWaveBuilder.Push(block); QueueWaves();
         }
         if (batch.finished) {
            fWaveBuilder.FlushBoard(batch.board); QueueWaves(); fEventBuilder.FinishBoard(batch.board);
         }
         if (!batch.bytes && !batch.finished) { fWaiting = true; break; }
      }
   } catch (const std::exception &error) {
      SetStateError(error.what()); Error("Process", "%s", error.what());
   }
   SetStopEvent(); SetStopLoop();
}
