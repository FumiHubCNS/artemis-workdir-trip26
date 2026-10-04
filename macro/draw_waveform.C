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
   if (tree->SetBranchAddress("w", &waves) < 0) return 1;
   tree->GetBranch("w")->SetAutoDelete(false);
   tree->SetBranchStatus("*", false);
   tree->SetBranchStatus("w*", true);
   if (tree->GetEntry(entry) <= 0 ||
       index < 0 || index >= waves->GetEntriesFast()) return 1;
   auto *w = static_cast<art::TSamidareWaveform *>(waves->At(index));
   auto *graph = new TGraph;
   graph->SetTitle(Form("board=%04x chip=%u ch=%u quality=%x;sample number;ADC",
                        w->boardId, w->chip, w->channel, w->quality));
   for (std::size_t i = 0; i < w->adc.size(); ++i) graph->SetPoint(i, w->sampleNumbers[i], w->adc[i]);
   graph->Draw("ALP");
   std::cout << "firstTimestamp=" << w->firstTimestamp << " hasStart=" << w->HasStart()
             << " startTimestamp=" << w->startTimestamp << '\n';
   tree->ResetBranchAddresses();
   return 0;
}
