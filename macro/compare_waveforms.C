#include "TSamidareWaveform.h"
#include "TFile.h"
#include "TTree.h"
#include "TClonesArray.h"
#include <iostream>

// Compare logical contents (ROOT files themselves have varying metadata).
int compare_waveforms(const char *left, const char *right, const char *treeName="waveforms",
                      const char *rightTreeName=nullptr)
{
   TFile a(left), b(right);
   auto *ta=a.Get<TTree>(treeName), *tb=b.Get<TTree>(rightTreeName ? rightTreeName : treeName);
   if (!ta || !tb || ta->GetEntries()!=tb->GetEntries()) return 1;
   TClonesArray ca("art::TSamidareWaveform"), cb("art::TSamidareWaveform");
   auto *pa=&ca, *pb=&cb;
   if (ta->SetBranchAddress("waveforms",&pa)<0 || tb->SetBranchAddress("waveforms",&pb)<0) return 1;
   ta->GetBranch("waveforms")->SetAutoDelete(false);
   tb->GetBranch("waveforms")->SetAutoDelete(false);
   ta->SetBranchStatus("*", false); ta->SetBranchStatus("waveforms*", true);
   tb->SetBranchStatus("*", false); tb->SetBranchStatus("waveforms*", true);
   for (Long64_t i=0;i<ta->GetEntries();++i) {
      if (ta->GetEntry(i)<=0 || tb->GetEntry(i)<=0 || pa->GetEntriesFast()!=pb->GetEntriesFast()) return 1;
      for (int ch=0;ch<pa->GetEntriesFast();++ch) {
         auto *wa=static_cast<art::TSamidareWaveform *>(pa->At(ch));
         auto *wb=static_cast<art::TSamidareWaveform *>(pb->At(ch));
         if (wa->boardId!=wb->boardId || wa->chip!=wb->chip || wa->channel!=wb->channel ||
             wa->quality!=wb->quality || wa->firstTimestamp!=wb->firstTimestamp ||
             wa->startTimestamp!=wb->startTimestamp || wa->sampleNumbers!=wb->sampleNumbers ||
             wa->timestamps!=wb->timestamps || wa->adc!=wb->adc) {
            std::cerr << "mismatch entry=" << i << " channel index=" << ch << '\n'; return 1;
         }
      }
   }
   ta->ResetBranchAddresses(); tb->ResetBranchAddresses();
   std::cout << "identical waveforms: " << ta->GetEntries() << " entries\n";
   return 0;
}
