#include "TSamidareWaveform.h"
#include "TFile.h"
#include "TTree.h"
#include "TClonesArray.h"
#include <iostream>
#include <algorithm>

// Compare logical contents (ROOT files themselves have varying metadata).
int compare_waveforms(const char *left, const char *right, const char *treeName="tree",
                      const char *rightTreeName=nullptr)
{
   TFile a(left), b(right);
   auto *ta=a.Get<TTree>(treeName), *tb=b.Get<TTree>(rightTreeName ? rightTreeName : treeName);
   if (!ta || !tb || ta->GetEntries()!=tb->GetEntries()) return 1;
   TClonesArray ca("art::TSamidareWaveform"), cb("art::TSamidareWaveform");
   auto *pa=&ca, *pb=&cb;
   const char *ba=ta->GetBranch("w") ? "w" : "waveforms";
   const char *bb=tb->GetBranch("w") ? "w" : "waveforms";
   if (ta->SetBranchAddress(ba,&pa)<0 || tb->SetBranchAddress(bb,&pb)<0) return 1;
   ta->GetBranch(ba)->SetAutoDelete(false);
   tb->GetBranch(bb)->SetAutoDelete(false);
   ta->SetBranchStatus("*", false); ta->SetBranchStatus(Form("%s*",ba), true);
   tb->SetBranchStatus("*", false); tb->SetBranchStatus(Form("%s*",bb), true);
   for (Long64_t i=0;i<ta->GetEntries();++i) {
      if (ta->GetEntry(i)<=0 || tb->GetEntry(i)<=0 || pa->GetEntriesFast()!=pb->GetEntriesFast()) return 1;
      for (int ch=0;ch<pa->GetEntriesFast();++ch) {
         auto *wa=static_cast<art::TSamidareWaveform *>(pa->At(ch));
         auto *wb=static_cast<art::TSamidareWaveform *>(pb->At(ch));
         if (wa->GetSegID()!=wb->GetSegID() || wa->GetGeo()!=wb->GetGeo() || wa->GetCh()!=wb->GetCh() ||
             wa->GetPattern()!=wb->GetPattern() || wa->GetTimestamp()!=wb->GetTimestamp() ||
             wa->GetOffset()!=wb->GetOffset() || wa->GetNumSample()!=wb->GetNumSample() ||
             !std::equal(wa->GetSample(), wa->GetSample()+wa->GetNumSample(), wb->GetSample()) ||
             !std::equal(wa->GetClock(), wa->GetClock()+wa->GetNumSample(), wb->GetClock())) {
            std::cerr << "mismatch entry=" << i << " channel index=" << ch << '\n'; return 1;
         }
      }
   }
   ta->ResetBranchAddresses(); tb->ResetBranchAddresses();
   std::cout << "identical waveforms: " << ta->GetEntries() << " entries\n";
   return 0;
}
