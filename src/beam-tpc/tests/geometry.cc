#include "TBeamReadoutPadConditionProcessor.h"
#include "TCatReadoutPadArray.h"
#include "TCatReadoutPad.h"
#include "TConditionBit.h"
#include "yaml-cpp/yaml.h"
#include <fstream>
#include <cmath>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

void Configure(art::TBeamReadoutPadConditionProcessor &p, art::TEventCollection &col, const std::string &options) {
   auto *params = new art::TParameterStrings;
   YAML::Load("Type: 33\n" + options) >> params;
   p.SetParameters(params);
   p.InitProc(&col);
}
int main(int argc, char **argv) {
   assert(argc == 2);
   for (int kind = 0; kind < 2; ++kind) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TBeamReadoutPadConditionProcessor p;
      Configure(p, col, kind == 0 ? "ModuleFlipX: [1, 0]\nModuleOffsetX: [0, 0]\nModuleOffsetZ: [0, 10]\n" : "");
      assert(!p.IsError());
      auto *pads = p.GetPadArray();
      assert(pads->GetEntriesFast() == (kind ? 60 : 120));
      std::ifstream ref(argv[1]);
      assert(ref);
      int group, id, count = 0;
      double x, z, vx[3], vz[3];
      while (ref >> group >> id >> x >> z >> vx[0] >> vz[0] >> vx[1] >> vz[1] >> vx[2] >> vz[2]) {
         if (group != kind) continue;
         auto *pad = dynamic_cast<art::TCatReadoutPad *>(pads->At(id));
         assert(pad && pad->GetID() == id);
         assert(std::abs(pad->X() - x) < 1e-10 && std::abs(pad->Y() - z) < 1e-10);
         // Python uses 0.0174533 for rotations; allow its
         // ~2e-6 mm rounding, and compare vertices without winding dependence.
         for (int k = 0; k < 3; ++k) {
            bool match = false;
            for (int j = 0; j < 3; ++j)
               if (std::hypot(pad->VertexX()[j] - vx[k], pad->VertexY()[j] - vz[k]) < 3e-6) match = true;
            assert(match);
         }
         ++count;
      }
      assert(count == pads->GetEntriesFast());
   }
   {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TBeamReadoutPadConditionProcessor p;
      Configure(p, col, "ModuleFlipX: [1]\nModuleOffsetX: [2.5]\nModuleOffsetZ: [-7]\n");
      assert(!p.IsError());
      auto *pad = static_cast<art::TCatReadoutPad *>(p.GetPadArray()->At(0));
      assert(std::abs(pad->X() - 17.5) < 1e-10 && pad->Y() == -7);
   }
   for (auto options : {"ModuleFlipX: [0, 1]\n", "ModuleFlipX: [2]\n", "ModuleOffsetZ: [0, 10]\n"}) {
      art::TEventCollection col;
      art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TBeamReadoutPadConditionProcessor p;
      Configure(p, col, options);
      assert(p.IsError());
   }
}
