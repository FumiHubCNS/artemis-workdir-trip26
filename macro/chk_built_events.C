#include "TSamidareEventInfo.h"
#include "TSamidareWaveform.h"
#include "TClonesArray.h"
#include "TFile.h"
#include "TTree.h"
#include <iostream>

// Inspect the direct TSamidareEventStore output (default collection names).
int chk_built_events(const char *filename, Long64_t maxEntries=8, const char *treeName="tree")
{
   TFile file(filename);
   auto *tree=file.Get<TTree>(treeName);
   if (!tree) return 1;
   TClonesArray storage("art::TSamidareWaveform"); auto *waves=&storage;
   art::TSamidareEventInfo metadata; auto *info=&metadata;
   // Resolve by dictionary name explicitly for interpreted ROOT sessions.
   if (tree->SetBranchAddress("waveforms",&waves)<0 ||
       tree->SetBranchAddress("samidareEventInfo",&info,
                              TClass::GetClass("art::TSamidareEventInfo"),kOther_t,true)<0) return 1;
   tree->GetBranch("waveforms")->SetAutoDelete(false);
   tree->GetBranch("samidareEventInfo")->SetAutoDelete(false);
   tree->SetBranchStatus("*",false);
   tree->SetBranchStatus("waveforms*",true);
   tree->SetBranchStatus("samidareEventInfo*",true);
   Long64_t checked=0, incomplete=0, ambiguous=0;
   for (Long64_t entry=0;entry<tree->GetEntries() && (maxEntries<0 || entry<maxEntries);++entry) {
      if (tree->GetEntry(entry)<=0) return 2;
      ++checked;
      incomplete += !info->complete; ambiguous += info->ambiguous;
      std::cout << "event=" << info->eventNumber << " file=" << info->inputFileIndex
                << " t=" << info->timestamp << " channels=" << waves->GetEntriesFast()
                << " chipMask=0x" << std::hex << info->chipMask
                << " missing=0x" << info->missingChipMask << " quality=0x" << info->quality
                << std::dec << " complete=" << info->complete
                << " ambiguous=" << info->ambiguous << " built=" << info->built << '\n';
      // Display the chip start offsets once per chip, without truncating timestamps.
      for (int i=0;i<waves->GetEntriesFast();i+=32) {
         auto *w=static_cast<art::TSamidareWaveform *>(waves->At(i));
         std::cout << "  chip=" << unsigned(w->GetGeo()) << " start=" << w->GetTimestamp()
                   << " samples=" << w->GetNumSample() << '\n';
      }
   }
   tree->ResetBranchAddresses();
   std::cout << "entries=" << tree->GetEntries() << " checked=" << checked
             << " incomplete=" << incomplete << " ambiguous=" << ambiguous << '\n';
   return 0;
}
