#include "TSamidareEventBuilder.h"
#include "TSamidareWaveform.h"
#include "TClonesArray.h"
#include "TFile.h"
#include "TTree.h"
#include <iostream>
#include <memory>

// Input may be a chk_waveforms tree, or an Artemis tree with branch waveforms.
// Load only the compact index for sorting; ADC payloads are reread per event.
int chk_events(const char *input, const char *output = "events.root",
               ULong64_t window = 0, const char *treeName = "tree",
               unsigned expectedChipMask = 0xf)
{
   using namespace art::samidare;
   TFile in(input, "READ");
   auto *source = in.Get<TTree>(treeName);
   if (!source || expectedChipMask > 0xff) return 1;
   TClonesArray storage("art::TSamidareWaveform");
   auto *channels = &storage;
   const char *branch = source->GetBranch("w") ? "w" : "waveforms";
   if (source->SetBranchAddress(branch, &channels) < 0) return 1;
   // Artemis output may persist the branch's AutoDelete bit. This buffer is
   // caller-owned and must never be deleted by GetEntry().
   source->GetBranch(branch)->SetAutoDelete(false);
   source->SetBranchStatus("*", false);
   source->SetBranchStatus(Form("%s*", branch), true);
   std::vector<TWaveformReference> refs;
   std::map<TSourceKey, ULong64_t> lastStart;
   ULong64_t excluded = 0;
   for (Long64_t i = 0; i < source->GetEntries(); ++i) {
      if (source->GetEntry(i) <= 0 || channels->GetEntriesFast() != 32) return 2;
      auto *w = static_cast<art::TSamidareWaveform *>(channels->At(0));
      for (int ch = 0; ch < 32; ++ch) {
         auto *other = static_cast<art::TSamidareWaveform *>(channels->At(ch));
         if (other->GetSegID() != w->GetSegID() || other->GetGeo() != w->GetGeo() || other->GetCh() != ch ||
             other->GetTimestamp() != w->GetTimestamp() || other->GetPattern() != w->GetPattern()) {
            std::cerr << "not a reconstructed chip acquisition at entry " << i << '\n'; return 2;
         }
      }
      if (!w->HasStart()) { ++excluded; continue; }
      const TSourceKey key{static_cast<std::uint16_t>(w->GetSegID()), static_cast<std::uint8_t>(w->GetGeo())};
      const auto previous = lastStart.find(key);
      if (previous != lastStart.end() && w->GetTimestamp() < previous->second) {
         std::cerr << "start timestamp went backwards: split runs/reset epochs before matching\n";
         return 2;
      }
      lastStart[key] = w->GetTimestamp();
      refs.push_back({key, w->GetTimestamp(), static_cast<std::uint64_t>(i)});
   }
   const auto events = BuildEvents(std::move(refs), window);
   TFile out(output, "RECREATE");
   if (out.IsZombie()) return 1;
   TTree tree("tree", "Timestamp-matched waveforms");
   TClonesArray eventStorage("art::TSamidareWaveform", 128);
   auto *waves = &eventStorage;
   ULong64_t eventNumber = 0, timestamp = 0;
   UInt_t chipMask = 0, quality = 0;
   Bool_t complete = false, ambiguous = false;
   tree.Branch("waveforms", &waves);
   tree.Branch("eventNumber", &eventNumber);
   tree.Branch("timestamp", &timestamp);
   tree.Branch("chipMask", &chipMask);
   tree.Branch("quality", &quality);
   tree.Branch("complete", &complete);
   tree.Branch("ambiguous", &ambiguous);
   std::uint64_t incomplete = 0;
   for (const auto &event : events) {
      eventStorage.Clear("C");
      timestamp = event.timestamp;
      ambiguous = event.ambiguous;
      chipMask = quality = 0;
      std::set<UShort_t> boards;
      for (const auto entry : event.entries) {
         if (source->GetEntry(entry) <= 0) return 2;
         for (int ch = 0; ch < channels->GetEntriesFast(); ++ch) {
            auto *w = static_cast<art::TSamidareWaveform *>(channels->At(ch));
            boards.insert(w->GetSegID());
            if (w->GetGeo() < 8) chipMask |= 1u << w->GetGeo();
            quality |= w->GetPattern();
            *static_cast<art::TSamidareWaveform *>(eventStorage.ConstructedAt(eventStorage.GetEntriesFast())) = *w;
         }
      }
      // Prototype completeness is deliberately for a single board only.
      complete = boards.size() == 1 && chipMask == expectedChipMask;
      if (!complete) ++incomplete;
      if (tree.Fill() < 0) return 2;
      if (eventNumber < 8)
         std::cout << "event=" << eventNumber << " t=" << timestamp
                   << " channels=" << eventStorage.GetEntriesFast()
                   << " chipMask=0x" << std::hex << chipMask << " quality=0x" << quality
                   << std::dec << " complete=" << complete << '\n';
      ++eventNumber;
   }
   if (tree.Write() <= 0) return 2;
   source->ResetBranchAddresses();
   std::cout << "events=" << eventNumber << " incomplete=" << incomplete
             << " missing-start groups excluded=" << excluded << '\n';
   return 0;
}
