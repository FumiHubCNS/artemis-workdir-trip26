#include "TSamidareEventStore.h"
#include "TSamidareMappingProcessor.h"
#include "TSamidareMap.h"
#include "TSamidareEventInfo.h"
#include "TSamidarePulseShapeProcessor.h"
#include "TSamidareRawDataFadc.h"
#include "TCatPulseShape.h"
#include "TCatReadoutPad.h"
#include "../glast-si/TCatCribSSDPad.h"
#include "TCategorizedData.h"
#include "TEventHeader.h"
#include "TConditionBit.h"
#include "TFile.h"
#include "TTree.h"
#include "yaml-cpp/yaml.h"
#include "fixtures.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

class Store : public art::TSamidareEventStore {
public:
   bool ended = false;
   void SetEndOfRun() override { ended = true; }
};
void Configure(art::TProcessor &processor, const std::string &yaml, art::TEventCollection &col)
{
   auto *parameters = new art::TParameterStrings;
   YAML::Load(yaml) >> parameters;
   processor.SetParameters(parameters);
   processor.InitProc(&col);
   if (processor.IsError()) std::cerr << processor.GetErrorMessage() << '\n';
}
template<class T> T *Collection(art::TEventCollection &col, const char *name)
{ return *reinterpret_cast<T **>(col.GetObjectRef(name)); }

int main(int argc, char **argv)
{
   // Coordinate conventions, quality and waveform contents survive conversion.
   for (bool silicon : {false, true}) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TCategorizedData categorized;
      col.Add("catdata", &categorized, true);
      TObjArray pads;
      pads.SetOwner(true);
      Double_t vx[]{0, 1, 0}, vy[]{0, 0, 1};
      Int_t neighbors[]{0};
      if (silicon) {
         auto *pad = new art::TCatCribSSDPad(0, 3, 12, 34, vx, vy, 1, 0, neighbors, 56, 78, 90);
         pad->SetStatus(art::TCatCribSSDPad::kBad);
         pads.Add(pad);
      } else {
         auto *pad = new art::TCatReadoutPad(0, 3, 12, 34, vx, vy, 1);
         pad->SetStatus(art::TCatReadoutPad::kBad);
         pads.Add(pad);
      }
      col.AddInfo("geometry", &pads, true);
      art::TSamidareRawDataFadc raw;
      raw.SetCatInfo(60, 0, 0);
      raw.SetFadcInfo64((1ULL << 40) + 123, 0, 0);
      raw.Add(123); raw.Add(456);
      categorized.Add(&raw);
      art::TSamidarePulseShapeProcessor processor;
      Configure(processor, "InputCollection: [catdata]\nOutputCollection: pulse\nCatID: 60\nReadoutPad: geometry\n", col);
      assert(processor.IsReady());
      processor.Process();
      assert(!processor.IsError());
      auto *pulses = Collection<TClonesArray>(col, "pulse");
      assert(pulses->GetEntriesFast() == 1);
      auto *pulse = static_cast<art::TCatPulseShape *>(pulses->At(0));
      assert(pulse->GetX() == (silicon ? 56 : 12));
      assert(pulse->GetZ() == (silicon ? 90 : 34));
      if (silicon) assert(pulse->GetY() == 78);
      assert(pulse->TestQualityBit(art::TCatPulseShape::kBadPad));
      assert(!pulse->IsValid());
      assert(pulse->GetTime() == double((1ULL << 40) + 123));
      assert(pulse->GetNumSample() == 2 && pulse->GetSample()[1] == 456);
      art::TCatPulseShape copy;
      pulse->Copy(copy);
      assert(copy.GetX() == pulse->GetX() && copy.GetZ() == pulse->GetZ());
      // A configured geometry must not silently produce an unpositioned hit.
      raw.SetCatInfo(60, 7, 0);
      processor.Process();
      assert(processor.IsError());
   }
   {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TSamidarePulseShapeProcessor processor;
      Configure(processor, "ReadoutPad: nonexistent\n", col);
      assert(processor.IsError());
   }
   // Optional read-only initialization check against real capture files and maps.
   if (argc == 3 || argc == 4) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      Store store;
      Configure(store, std::string("MapConfig: '") + argv[1] + "'\nInputFiles: ['" + argv[2] + "']\nMaxBufferedWaveforms: 32768\nEventWindowBefore: 1\nEventWindowAfter: 1\n", col);
      assert(store.IsReady());
      art::TSamidareMappingProcessor mapper;
      Configure(mapper, std::string("MapConfig: '") + argv[1] + "'\n", col);
      assert(mapper.IsReady());
      if (argc == 4) {
         unsigned long long events[2]{}, incomplete[2]{};
         auto *info = Collection<art::TSamidareEventInfo>(col, "samidareEventInfo");
         while (!store.ended) {
            store.Process();
            assert(!store.IsError());
            if (store.ended) break;
            assert(info->resetEpoch == 0 || info->resetEpoch == 1);
            ++events[info->resetEpoch];
            if (!info->complete) ++incomplete[info->resetEpoch];
         }
         std::cout << "epoch0 events=" << events[0] << " incomplete=" << incomplete[0]
                   << "; epoch1 events=" << events[1] << " incomplete=" << incomplete[1] << '\n';
      }
      return 0;
   }
   assert(art::samidare::ParseBoardID("2F2BFA0C2A") == 202601270314ULL);
   assert(art::samidare::ParseBoardID("1234567890") == 0x1234567890ULL);
   for (const auto *invalid : {"", "-1", "YYYYYYYYYY", "2F2BFA0C2Az", "10000000000"}) {
      bool rejected = false;
      try { art::samidare::ParseBoardID(invalid); }
      catch (const std::invalid_argument &) { rejected = true; }
      assert(rejected);
   }
   {
      Capture first("auto_2F2BFA0C2A"), second("auto_2F2BFA0C16");
      first.Wave(0, 2, 100); second.Wave(0, 2, 100);
      first.Close(); second.Close();
      const auto mapPath = first.path + ".map", configPath = first.path + ".conf";
      { std::ofstream map(mapPath); map << "63 7 2F2BFA0C2A 0 0\n63 8 2f2bfa0c16 0 0\n"; }
      { std::ofstream config(configPath); config << mapPath << " 1\n"; }
      for (bool reverse : {false, true}) {
         art::TEventCollection col;
         art::TConditionBit condition;
         col.Add(art::TLoop::kConditionName, &condition);
         Store store;
         Configure(store, "InputFiles: ['" + (reverse ? second.path : first.path) + "', '" +
                   (reverse ? first.path : second.path) + "']\nMapConfig: '" + configPath +
                   "'\nExpectedChipMask: 1\n", col);
         assert(store.IsReady());
         art::TSamidareMappingProcessor mapper;
         Configure(mapper, "MapConfig: '" + configPath + "'\n", col);
         assert(mapper.IsReady());
         store.Process(); mapper.Process();
         assert(!store.IsError());
         auto *info = Collection<art::TSamidareEventInfo>(col, "samidareEventInfo");
         assert(info->hardwareBoardIds.size() == 2);
         assert(info->hardwareBoardIds[reverse ? 1 : 0] == 0x2F2BFA0C2AULL);
         auto *category = Collection<art::TCategorizedData>(col, "catdata")->FindCategory(63);
         assert(category && category->GetEntriesFast() == 2);
         auto *raws = Collection<TClonesArray>(col, "waveforms");
         for (int i = 0; i < raws->GetEntriesFast(); ++i) {
            auto *raw = static_cast<art::TSamidareRawDataFadc *>(raws->At(i));
            if (raw->GetCh() == 0) assert(raw->GetDetID() == (raw->GetSegID() == 2 ? 7 : 8));
         }
      }
      std::remove(mapPath.c_str()); std::remove(configPath.c_str());
   }
   // Retain pre-reset tails; a source without a regression joins only epoch 1.
   // Equal timestamps in different epochs must never merge.
   {
      Capture a("reset-a"), b("reset-b"), c("reset-c");
      a.Wave(0, 3, 1000); a.Wave(0, 2, 10); a.Wave(0, 4, 1000);
      b.Wave(0, 5, 2000); b.Wave(0, 3, 10); b.Wave(0, 2, 1000);
      c.Wave(0, 4, 10); c.Wave(0, 3, 1000);
      a.Close(); b.Close(); c.Close();
      for (unsigned chunk : {61u, 65536u}) for (unsigned workers : {1u, 3u}) {
         art::TEventCollection col;
         art::TConditionBit condition;
         col.Add(art::TLoop::kConditionName, &condition);
         Store store;
         Configure(store, "InputFiles: ['" + a.path + "', '" + b.path + "', '" + c.path +
                   "']\nInputBoardIDs: [10, 11, 12]\nExpectedChipMask: 1\nReadChunkBytes: " +
                   std::to_string(chunk) + "\nMaxWorkers: " + std::to_string(workers) + "\n", col);
         assert(store.IsReady());
         auto *info = Collection<art::TSamidareEventInfo>(col, "samidareEventInfo");
         auto *raws = Collection<TClonesArray>(col, "waveforms");
         unsigned count = 0, samples = 0;
         while (!store.ended) {
            store.Process();
            assert(!store.IsError());
            if (store.ended) break;
            assert(info->eventNumber == count);
            if (count < 2) {
               assert(info->resetEpoch == 0 && !info->complete);
               assert(info->boardMissingChipMasks[2] == 1);
               assert(raws->GetEntriesFast() == 32);
            } else {
               assert(info->resetEpoch == 1 && info->complete);
               assert(info->timestamp == (count == 2 ? 10 : 1000));
               assert(raws->GetEntriesFast() == 96);
            }
            for (int i = 0; i < raws->GetEntriesFast(); ++i)
               samples += static_cast<art::TSamidareRawDataFadc *>(raws->At(i))->GetNumSample();
            ++count;
         }
         assert(count == 4 && samples == 26 * 32);
      }
   }
   constexpr std::uint64_t base = (1ULL << 48) - 10000;
   Capture a("pipeline-a"), b("pipeline-b");
   a.Wave(0, 3, base + 100); a.Wave(1, 5, base + 105);
   a.Wave(0, 2, base + 1000); a.Wave(1, 4, base + 1005);
   b.Wave(0, 7, base + 90); b.Wave(1, 3, base + 95);
   b.Wave(0, 6, base + 990); b.Wave(1, 1, base + 995);
   a.Close(); b.Close();
   for (unsigned chunk : {61u, 65536u}) for (unsigned workers : {1u, 2u}) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      Store store;
      Configure(store,
         "InputFiles: ['" + a.path + "', '" + b.path + "']\n"
         "InputBoardIDs: [10, 11]\nExpectedChipMask: 3\n"
         "EventWindowBefore: 20\nEventWindowAfter: 20\n"
         "ReadChunkBytes: " + std::to_string(chunk) + "\nMaxWorkers: " + std::to_string(workers) + "\n", col);
      assert(store.IsReady());
      art::TCategorizedData categorized;
      col.Add("catdata", &categorized, true);
      art::TSamidarePulseShapeProcessor processor;
      Configure(processor, "InputCollection: [catdata]\nOutputCollection: pulse\nCatID: 60\n", col);
      assert(processor.IsReady());
      auto *raws = Collection<TClonesArray>(col, "waveforms");
      auto *pulses = Collection<TClonesArray>(col, "pulse");
      auto *info = Collection<art::TSamidareEventInfo>(col, "samidareEventInfo");
      auto *header = Collection<art::TEventHeader>(col, "eventheader");
      assert(pulses->GetClass() == art::TCatPulseShape::Class());
      const auto treePath = a.path + ".root";
      TFile output(treePath.c_str(), "RECREATE");
      TTree tree("events", "events");
      tree.Branch("pulse", &pulses);
      for (unsigned event = 0; event < 2; ++event) {
         categorized.Clear("C");
         store.Process();
         assert(!store.IsError() && !store.ended);
         assert(info->complete && info->built && !info->ambiguous);
         assert(info->eventNumber == event && info->missingChipMask == 0);
         assert((info->boardChipMasks == std::vector<UInt_t>{3, 3}));
         assert((info->boardIds == std::vector<UInt_t>{10, 11}));
         assert(header->GetTimestamp() == info->timestamp);
         assert(raws->GetEntriesFast() == 128);
         for (int i = 0; i < raws->GetEntriesFast(); ++i) {
            auto *raw = static_cast<art::TSamidareRawDataFadc *>(raws->At(i));
            raw->SetCatInfo(60, (raw->GetSegID() - 10) * 64 + raw->GetGeo() * 32 + raw->GetCh(), 0);
            categorized.Add(raw);
         }
         processor.Process();
         assert(!processor.IsError() && pulses->GetEntriesFast() == 128);
         for (int i = 0; i < pulses->GetEntriesFast(); ++i) {
            auto *pulse = static_cast<art::TCatPulseShape *>(pulses->At(i));
            const unsigned board = pulse->GetID() / 64;
            const unsigned chip = pulse->GetGeo();
            const unsigned lengths[2][2][2] = {{{3, 5}, {7, 3}}, {{2, 4}, {6, 1}}};
            assert(pulse->GetNumSample() == static_cast<int>(lengths[event][board][chip]));
            const auto peak = std::max_element(pulse->GetSample().begin(), pulse->GetSample().end());
            assert(pulse->GetMaxSample() == *peak);
            assert(pulse->GetMaxSampleOffset() == peak - pulse->GetSample().begin());
            const auto time = base + (event ? 1000 : 100) - board * 10 + chip * 5;
            assert(static_cast<std::uint64_t>(pulse->GetTime()) == time);
            for (int j = 0; j < pulse->GetNumSample(); ++j) {
               assert(pulse->GetSample()[j] == TestADC(chip, j, pulse->GetCh()));
               assert(pulse->GetClock()[j] == j);
            }
            art::TCatPulseShape copy;
            pulse->Copy(copy);
            assert(copy.GetTime() == pulse->GetTime() && copy.GetSample() == pulse->GetSample());
         }
         tree.Fill();
      }
      store.Process();
      assert(store.ended && !store.IsError());
      tree.Write();
      tree.SetDirectory(nullptr);
      output.Close();
      TFile input(treePath.c_str(), "READ");
      TTree *restored = nullptr;
      input.GetObject("events", restored);
      assert(restored && restored->GetEntries() == 2);
      TClonesArray *readPulses = nullptr;
      restored->SetBranchAddress("pulse", &readPulses);
      assert(restored->GetEntry(0) > 0);
      assert(readPulses && readPulses->GetClass() == art::TCatPulseShape::Class());
      assert(readPulses->GetEntriesFast() == 128);
      auto *first = static_cast<art::TCatPulseShape *>(readPulses->At(0));
      assert(first);
      assert(static_cast<std::uint64_t>(first->GetTime()) == base + 100);
      restored->ResetBranchAddresses();
      delete readPulses;
      input.Close();
      std::remove(treePath.c_str());
   }
   // YAML validation must reject unsafe or ambiguous configurations before reads.
   for (const auto &options : {"InputBoardIDs: [0, 0]\n", "InputBoardIDs: [0, 1]\nMaxWorkers: 0\n",
                              "InputBoardIDs: [0, 1]\nMaxInputFiles: 1\n",
                              "InputBoardIDs: [0, 1]\nEventWindowBefore: -1\n"}) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      Store store;
      Configure(store, "InputFiles: ['" + a.path + "', '" + b.path + "']\n" + options, col);
      assert(store.IsError());
   }
}
