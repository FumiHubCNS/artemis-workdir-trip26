#include "TSamidareWaveform.h"
#include "TClonesArray.h"
#include "TFile.h"
#include "TGraph.h"
#include "TTree.h"
#include <iostream>

int draw_waveform(const char *filename, Long64_t entry = 0, int index = 0,
                   const char *treeName = "tree")
{
   TFile file(filename);
   auto *tree = file.Get<TTree>(treeName);
   if (!tree || entry < 0 || entry >= tree->GetEntries()) return 1;
   TClonesArray storage("art::TSamidareWaveform");
   auto *waves = &storage;
   const char *branch = tree->GetBranch("w") ? "w" : "waveforms";
   if (tree->SetBranchAddress(branch, &waves) < 0) return 1;
   tree->GetBranch(branch)->SetAutoDelete(false);
   tree->SetBranchStatus("*", false);
   tree->SetBranchStatus(Form("%s*", branch), true);
   if (tree->GetEntry(entry) <= 0 ||
       index < 0 || index >= waves->GetEntriesFast()) return 1;
   auto *w = static_cast<art::TSamidareWaveform *>(waves->At(index));
   auto *graph = new TGraph;
   graph->SetTitle(Form("board=%04x chip=%u ch=%u quality=%x;sample number;ADC",
                        w->GetSegID(), w->GetGeo(), w->GetCh(), w->GetPattern()));
   for (Int_t i = 0; i < w->GetNumSample(); ++i) graph->SetPoint(i, w->GetClock()[i], w->GetSample()[i]);
   graph->Draw("ALP");
   std::cout << "firstTimestamp=" << w->GetTimestamp() << " hasStart=" << w->HasStart()
             << '\n';
   tree->ResetBranchAddresses();
   return 0;
}
