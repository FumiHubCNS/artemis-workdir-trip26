// Read-only capture audit. Output files are created only in the supplied directory.
#include "TSamidareEventStore.h"
#include "TSamidareEventInfo.h"
#include "TSamidareMappingProcessor.h"
#include "TSamidarePulseShapeProcessor.h"
#include "TSamidareMultiFileReader.h"
#include "TSamidareMap.h"
#include "TCatPulseShape.h"
#include "TConditionBit.h"
#include "TClonesArray.h"
#include "TFile.h"
#include "TTree.h"
#include "yaml-cpp/yaml.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <stdexcept>
class AuditStore : public art::TSamidareEventStore {
public:
   bool ended = false;
   void SetEndOfRun() override { ended = true; }
};
void Configure(art::TProcessor &processor, const std::string &yaml, art::TEventCollection &col) {
   auto *parameters = new art::TParameterStrings;
   YAML::Load(yaml) >> parameters;
   processor.SetParameters(parameters);
   processor.InitProc(&col);
   if (processor.IsError()) throw std::runtime_error(processor.GetErrorMessage());
}
template<class T> T *Collection(art::TEventCollection &col, const char *name)
{ return *reinterpret_cast<T **>(col.GetObjectRef(name)); }
template<class T> void Write(std::ofstream &out, const T &value)
{ out.write(reinterpret_cast<const char *>(&value), sizeof(value)); }
int main(int argc, char **argv) try {
   if (argc < 4) throw std::runtime_error("Usage: audit_capture MAP_CONFIG OUTPUT_DIR CAPTURE.bin ...");
   const std::filesystem::path destination(argv[2]);
   std::filesystem::create_directories(destination);
   std::string inputs = "InputFiles: [";
   for (int f = 3; f < argc; ++f) {
      if (f > 3) inputs += ", ";
      inputs += "'" + std::string(argv[f]) + "'";
      art::samidare::TSamidareMultiFileReader reader({argv[f]}, {0}, 65536, 1);
      std::ofstream raw(destination / (std::filesystem::path(argv[f]).stem().string() + ".decoded"), std::ios::binary);
      std::uint64_t blocks = 0, rejected = 0, dropped = 0;
      while (true) {
         const auto batches = reader.NextBatch();
         if (batches.empty()) break;
         for (const auto &batch : batches) {
            rejected += batch.rejected; dropped += batch.droppedBytes;
            for (const auto &b : batch.blocks) {
               Write(raw, b.timestamp); Write(raw, b.chip); Write(raw, b.sample);
               for (auto adc : b.adc) Write(raw, adc);
               ++blocks;
            }
         }
      }
      std::cout << "RAW " << argv[f] << " blocks=" << blocks << " rejected=" << rejected << " dropped=" << dropped << '\n';
   }
   inputs += "]\nMapConfig: '" + std::string(argv[1]) + "'\nEventWindowBefore: 1\nEventWindowAfter: 1\nMaxBufferedWaveforms: 32768\n";
   for (int build : {0, 1}) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      AuditStore store;
      Configure(store, inputs + "BuildEvents: " + std::to_string(build) + "\n", col);
      art::TSamidareMappingProcessor mapper;
      Configure(mapper, "MapConfig: '" + std::string(argv[1]) + "'\n", col);
      art::TSamidarePulseShapeProcessor pulse;
      Configure(pulse, "CatID: 63\nOutputCollection: at\n", col);
      auto *at = Collection<TClonesArray>(col, "at");
      const auto prefix = destination / ("built" + std::to_string(build));
      std::ofstream output(prefix.string() + ".waves", std::ios::binary);
      TFile file((prefix.string() + ".root").c_str(), "RECREATE");
      TTree tree("tree", "SSD capture audit: raw, uncorrected ADC");
      tree.Branch("at", &at);
      std::uint64_t events = 0, count = 0, gt400 = 0, ge400 = 0;
      while (true) {
         store.Process();
         if (store.IsError()) throw std::runtime_error(store.GetErrorMessage());
         if (store.ended) break;
         mapper.Process(); pulse.Process();
         if (pulse.IsError()) throw std::runtime_error(pulse.GetErrorMessage());
         for (int i = 0; i < at->GetEntriesFast(); ++i) {
            const auto *p = static_cast<art::TCatPulseShape *>(at->At(i));
            const std::uint64_t header[] = {static_cast<std::uint64_t>(p->GetID()),
               static_cast<std::uint64_t>(p->GetGeo()), static_cast<std::uint64_t>(p->GetCh()),
               static_cast<std::uint64_t>(p->GetTime()), static_cast<std::uint64_t>(p->GetNumSample())};
            for (auto h : header) Write(output, h);
            for (auto v : p->GetSample()) Write(output, static_cast<std::uint16_t>(v));
            for (auto v : p->GetClock()) Write(output, static_cast<std::uint16_t>(v));
            ++count;
            gt400 += p->GetMaxSample() > 400; ge400 += p->GetMaxSample() >= 400;
         }
         tree.Fill(); ++events;
      }
      tree.Write(); tree.SetDirectory(nullptr); file.Close();
      TFile read((prefix.string() + ".root").c_str());
      auto *restored = read.Get<TTree>("tree");
      if (!restored || restored->GetEntries() != static_cast<Long64_t>(events)) throw std::runtime_error("ROOT event count mismatch");
      const auto selected = restored->Draw("at.fMaxSample", "at.fMaxSample>400", "goff");
      if (selected != static_cast<Long64_t>(gt400)) throw std::runtime_error("ROOT peak selection mismatch");
      std::cout << "PIPELINE build=" << build << " events=" << events << " waves=" << count
                << " gt400=" << gt400 << " ge400=" << ge400 << " ROOT_selected=" << selected << '\n';
   }
   return 0;
} catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
