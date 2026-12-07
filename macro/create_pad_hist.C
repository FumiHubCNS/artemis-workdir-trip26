#include "TCatReadoutPadArray.h"
#include "TCatReadoutPad.h"
#include "../src/glast-si/TCatCribSSDPadArray.h"
#include "../src/glast-si/TCatCribSSDPad.h"
#include "TTree.h"
#include "TList.h"
#include "TDirectory.h"
#include "TROOT.h"
#include "TH2Poly.h"
#include <algorithm>

namespace samidare_pad_hist {
template<class Array, class Pad>
void Create(TTree *tree, const char *collection, const char *name,
            double xmin, double xmax, double ymin, double ymax, const char *legacyName)
{
   auto *object = tree->GetUserInfo()->FindObject(collection);
   if (!object) {
      object = tree->GetUserInfo()->FindObject(legacyName);
      if (object) collection = legacyName;
   }
   auto *pads = dynamic_cast<Array *>(object);
   if (!pads) {
      Error("create_pad_hist", "%s: expected %s, found %s", collection,
            Array::Class_Name(), object ? object->ClassName() : "no saved pad information");
      return;
   }
   // CreateHist assumes a dense array of the correct pad type.
   if (!pads->GetEntriesFast()) {
      Error("create_pad_hist", "%s is empty", collection);
      return;
   }
   for (int i = 0; i < pads->GetEntriesFast(); ++i) {
      auto *pad = dynamic_cast<Pad *>(pads->At(i));
      if (!pad || pad->GetNumPoints() < 3) {
         Error("create_pad_hist", "%s: missing or invalid pad at index %d", collection, i);
         return;
      }
      // Keep shifted module geometries visible without editing axis limits.
      for (int j = 0; j < pad->GetNumPoints(); ++j) {
         xmin = std::min(xmin, pad->VertexX()[j] - 1.);
         xmax = std::max(xmax, pad->VertexX()[j] + 1.);
         ymin = std::min(ymin, pad->VertexY()[j] - 1.);
         ymax = std::max(ymax, pad->VertexY()[j] + 1.);
      }
   }
   if (gDirectory->GetList()->FindObject(name)) {
      Info("create_pad_hist", "%s already exists; keeping the existing histogram", name);
      return;
   }
   auto *hist = pads->CreateHist(name, name, xmin, xmax, ymin, ymax);
   // TH2Poly normally registers itself. SetDirectory also handles AddDirectory(false).
   hist->SetDirectory(gDirectory);
   Info("create_pad_hist", "%s: created %d pad bins from %s", name, hist->GetNumberOfBins(), collection);
}
}

void create_pad_hist(TTree *inputTree = nullptr)
{
   if (!gDirectory) {
      Error("create_pad_hist", "No current ROOT directory");
      return;
   }
   if (!inputTree) gDirectory->GetObject("tree", inputTree);
   if (!inputTree) inputTree = dynamic_cast<TTree *>(gROOT->FindObject("tree"));
   if (!inputTree || !inputTree->GetUserInfo()) {
      Error("create_pad_hist", "No tree with user information; open the output ROOT file or pass a TTree pointer");
      return;
   }
   using namespace samidare_pad_hist;
   Create<art::TCatReadoutPadArray, art::TCatReadoutPad>(inputTree, "recoil_pad", "hPadCat", -160, 160, -160, 160, "ReadoutPadTpc");
   if (inputTree->GetUserInfo()->FindObject("beam_u_pad") || inputTree->GetUserInfo()->FindObject("beam_d_pad")) {
      Create<art::TCatReadoutPadArray, art::TCatReadoutPad>(inputTree, "beam_u_pad", "hPadBeamU", -18, 18, -3, 19, "beam_u_pad");
      Create<art::TCatReadoutPadArray, art::TCatReadoutPad>(inputTree, "beam_d_pad", "hPadBeamD", -18, 18, -3, 9, "beam_d_pad");
   } else {
      Create<art::TCatReadoutPadArray, art::TCatReadoutPad>(inputTree, "beam_pad", "hPadMini", -16, 16, -16, 16, "ReadoutPadMini");
   }
   Create<art::TCatCribSSDPadArray, art::TCatCribSSDPad>(inputTree, "si_pad", "hPadSsd", -300, 300, -200, 200, "ReadoutPadSSD");
}
