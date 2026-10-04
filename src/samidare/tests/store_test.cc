#include "TSamidareEventStore.h"
#include "TSamidareWaveform.h"
#include "TSamidareEventInfo.h"
#include "TEventHeader.h"
#include "TEventCollection.h"
#include "TParameterStrings.h"
#include "TFile.h"
#include "TTree.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <stdexcept>

void require(bool ok) { if (!ok) throw std::runtime_error("store/I/O test failed"); }

int main()
{
   const auto dir = std::filesystem::temp_directory_path() /
      ("samidare-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
   require(std::filesystem::create_directory(dir));
   const auto input = (dir / "input.bin").string();
   {
      std::ofstream out(input, std::ios::binary);
      for (unsigned trigger=0; trigger<3; ++trigger) {
         const unsigned lengths[] = {3,1,7};
         for (unsigned sample=0; sample<lengths[trigger]; ++sample) {
            for (unsigned chip=0; chip<4; ++chip) {
               unsigned char b[60]{};
               b[0]=b[1]=b[4]=b[9]=0xaf; b[5]=b[8]=b[13]=b[56]=b[57]=0xfa; b[12]=0xff;
               b[2]=b[58]=chip; b[3]=b[59]=sample;
               const auto time = (1ULL << 40) + trigger*100 + sample;
               for (unsigned i=0;i<3;++i) {
                  const auto word = time >> (32-16*i);
                  b[6+4*i]=word>>8; b[7+4*i]=word;
               }
               for (unsigned ch=0; ch<32; ++ch) {
                  const unsigned adc=sample*100+ch;
                  for (unsigned bit=0; bit<10; ++bit) {
                     const unsigned pos=ch*10+bit;
                     b[16+pos/8] |= ((adc>>(9-bit))&1) << (7-pos%8);
                  }
               }
               out.write(reinterpret_cast<char *>(b),60);
            }
         }
      }
      // Incomplete frame must not be joined to the next input file.
      out.write("\xaf\xaf\x00",3);
   }
   art::TEventCollection collection;
   collection.Add(art::TLoop::kConditionName, new art::TConditionBit);
   collection.AddInfo(art::TLoop::kConditionName, new art::TConditionBit);
   art::TSamidareEventStore store;
   auto *params = new art::TParameterStrings; // owned by TProcessor
   params->Add("InputFiles", {input.c_str(), input.c_str()});
   params->Add("InputBoardIDs", {"42", "43"});
   params->Add("ReadChunkBytes", {"17"});
   params->Add("BuildEvents", {"0"});
   store.SetParameters(params);
   store.InitProc(&collection);
   require(!store.IsError());
   auto **ref = reinterpret_cast<TClonesArray **>(collection.GetObjectRef("waveforms"));
   require(ref && *ref);
   const auto output = (dir / "waves.root").string();
   {
      TFile file(output.c_str(), "CREATE");
      TTree tree("waveforms", "test");
      tree.Branch("waveforms", ref);
      for (unsigned entry=0;entry<24;++entry) {
         store.Process();
         require(!store.IsError() && (*ref)->GetEntriesFast()==32);
         for (unsigned ch=0;ch<32;++ch) {
            auto *wave = static_cast<art::TSamidareWaveform *>((*ref)->At(ch));
            require(wave->channel==ch && wave->boardId==(entry<12?42:43));
            require(wave->HasStart() && wave->startTimestamp>0xffffffffULL);
            require(wave->adc.size()==wave->timestamps.size() && wave->adc.size()==wave->sampleNumbers.size());
            for (std::size_t i=0;i<wave->adc.size();++i)
               require(wave->sampleNumbers[i]==i && wave->adc[i]==100*i+ch && wave->timestamps[i]==wave->startTimestamp+i);
         }
         require(tree.Fill()>0);
      }
      store.Process(); require((*ref)->GetEntriesFast()==0);
      require(tree.Write()>0);
   }
   {
      TFile file(output.c_str());
      auto *tree=file.Get<TTree>("waveforms"); require(tree && tree->GetEntries()==24);
      TClonesArray storage("art::TSamidareWaveform"); auto *waves=&storage;
      require(tree->SetBranchAddress("waveforms",&waves)>=0);
      require(tree->GetEntry(23)>0 && waves->GetEntriesFast()==32);
      auto *wave=static_cast<art::TSamidareWaveform *>(waves->At(31));
      require(wave->startTimestamp==(1ULL<<40)+200 && wave->adc.back()==631);
      require(wave->quality==art::samidare::kEndOfInput);
      tree->ResetBranchAddresses();
   }
   {
      art::TEventCollection events;
      events.Add(art::TLoop::kConditionName, new art::TConditionBit);
      events.AddInfo(art::TLoop::kConditionName, new art::TConditionBit);
      art::TSamidareEventStore eventStore;
      auto *settings = new art::TParameterStrings;
      settings->Add("InputFiles", {input.c_str(), input.c_str()});
      settings->Add("InputBoardIDs", {"42", "42"}); // same timestamp epoch in two independent files
      settings->Add("EventWindow", {"3"});
      settings->Add("ReadChunkBytes", {"17"});
      eventStore.SetParameters(settings);
      eventStore.InitProc(&events);
      require(!eventStore.IsError());
      auto **waves = reinterpret_cast<TClonesArray **>(events.GetObjectRef("waveforms"));
      auto **header = reinterpret_cast<art::TEventHeader **>(events.GetObjectRef("eventheader"));
      auto **info = reinterpret_cast<art::TSamidareEventInfo **>(events.GetObjectRef("samidareEventInfo"));
      const auto path = (dir / "events.root").string();
      {
         TFile file(path.c_str(), "CREATE"); TTree tree("events", "test");
         tree.Branch("waveforms", waves); tree.Branch("eventInfo", info);
         for (unsigned i=0;i<6;++i) {
            eventStore.Process();
            require(!eventStore.IsError() && (*waves)->GetEntriesFast()==128);
            require((*info)->built && (*info)->complete && !(*info)->ambiguous);
            require((*info)->eventNumber==i && (*header)->GetEventNumber()==i);
            require((*header)->GetEventNumberTotal()==i);
            require((*info)->chipMask==15 && (*info)->missingChipMask==0);
            require((*info)->inputFileIndex==i/3 && (*info)->boardId==42);
            require((*info)->timestamp==(1ULL<<40)+(i%3)*100);
            require((*header)->GetTimestamp()==static_cast<Long64_t>((*info)->timestamp));
            require((*info)->quality==(i%3==2 ? art::samidare::kEndOfInput : 0));
            const unsigned lengths[]={3,1,7};
            for (unsigned ch=0;ch<128;++ch) {
               auto *w=static_cast<art::TSamidareWaveform *>((*waves)->At(ch));
               require(w->chip==ch/32 && w->channel==ch%32 && w->adc.size()==lengths[i%3]);
            }
            require(tree.Fill()>0);
         }
         eventStore.Process(); require(!eventStore.IsError() && (*waves)->GetEntriesFast()==0);
         require(tree.Write()>0);
      }
      {
         TFile file(path.c_str()); auto *tree=file.Get<TTree>("events");
         require(tree && tree->GetEntries()==6);
         art::TSamidareEventInfo data; auto *ptr=&data;
         require(tree->SetBranchAddress("eventInfo", &ptr)>=0);
         require(tree->GetEntry(5)>0 && data.eventNumber==5 && data.inputFileIndex==1 && data.complete);
         tree->ResetBranchAddresses();
      }
   }
   std::filesystem::remove_all(dir);
}
