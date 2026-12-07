#include "TSamidarePulseShapeProcessor.h"

#include "TCategorizedData.h"
#include "TCatPulseShape.h"
#include "TSamidareRawDataFadc.h"
#include "TCatReadoutPad.h"
#include "../glast-si/TCatCribSSDPad.h"

#include "TClonesArray.h"
#include "TObjArray.h"
#include <algorithm>

ClassImp(art::TSamidarePulseShapeProcessor)

art::TSamidarePulseShapeProcessor::TSamidarePulseShapeProcessor()
{
   StringVec_t defInput;
   defInput.push_back("catdata");

   RegisterInputCollection("InputCollection", "input categorized data", fInputColName, defInput);
   RegisterOutputCollection("OutputCollection", "output pulse shape collection", fOutputColName, TString("pulse"));
   RegisterProcessorParameter("CatID", "category ID", fCatID,60);
   RegisterOptionalParameter("ReadoutPad", "Pad condition collection; empty disables position mapping",
                             fReadoutPadName, TString(""));
}

art::TSamidarePulseShapeProcessor::~TSamidarePulseShapeProcessor()
{
   delete fOutput;
}

void art::TSamidarePulseShapeProcessor::Init(TEventCollection *col)
{
   fCategorized = nullptr;
   fPads = nullptr;
   if (!fReadoutPadName.IsNull()) {
      fPads = dynamic_cast<TObjArray *>(col->GetInfo(fReadoutPadName));
      if (!fPads) {
         SetStateError(Form("ReadoutPad '%s' is missing or is not a pad array", fReadoutPadName.Data()));
         return;
      }
   }
   if (fInputColName.size() != 1) {
      SetStateError("InputCollection must contain exactly one categorized data collection");
      return;
   }

   auto *obj = col->Get(fInputColName.front());

   if (!obj) {
      SetStateError(Form("Input collection '%s' not found",fInputColName.front().Data()));
      return;
   }

   if (!obj->GetClass() || !obj->GetClass()->InheritsFrom(TCategorizedData::Class())) {
      SetStateError(Form("Input collection '%s' must be art::TCategorizedData (found %s)",
                         fInputColName.front().Data(),
                         obj->GetClass() ? obj->GetClass()->GetName() : obj->GetType()));
      return;
   }

   fCategorized = reinterpret_cast<TCategorizedData **>(obj->GetObjectRef());

   fOutput = new TClonesArray("art::TCatPulseShape");

   col->Add(fOutputColName, fOutput, fOutputIsTransparent);
}

void art::TSamidarePulseShapeProcessor::Process()
{
   if (!fOutput) return;
   fOutput->Clear("C");
   if (!fCategorized || !(*fCategorized)) return;

   TObjArray *cat = (*fCategorized)->FindCategory(fCatID);

   if (!cat) return;

   const Int_t nDet = cat->GetEntriesFast();

   for (Int_t iDet = 0; iDet < nDet; ++iDet) {

      auto *det = dynamic_cast<TObjArray *>(cat->At(iDet));
      if (!det) continue;

      auto *types = dynamic_cast<TObjArray *>(det->At(0));
      if (!types) continue;

      const Int_t nHit = types->GetLast() + 1;

      for (Int_t iHit = 0;iHit < nHit;++iHit) {
         auto *raw = dynamic_cast<TSamidareRawDataFadc *>(types->At(iHit));

         if (!raw) continue;

         TCatReadoutPad *tpcPad = nullptr;
         TCatCribSSDPad *ssdPad = nullptr;
         if (fPads) {
            const auto id = raw->GetDetID();
            auto *pad = id >= 0 && id < fPads->GetEntriesFast() ? fPads->At(id) : nullptr;
            tpcPad = dynamic_cast<TCatReadoutPad *>(pad);
            ssdPad = dynamic_cast<TCatCribSSDPad *>(pad);
            if (!tpcPad && !ssdPad) {
               SetStateError(Form("ReadoutPad '%s' has no supported pad for detector ID %d", fReadoutPadName.Data(), id));
               SetStopEvent();
               SetStopLoop();
               return;
            }
         }

         if (raw->GetTimestamp64() > (1ULL << 53)) {
            SetStateError("Timestamp exceeds the exact integer range of TCatPulseShape::fTime");
            SetStopEvent();
            SetStopLoop();
            return;
         }
         auto *pulse = static_cast<TCatPulseShape *>(fOutput->ConstructedAt(fOutput->GetEntriesFast()));
         pulse->Clear("C");
         pulse->SetID(raw->GetDetID());
         pulse->SetAuxID(raw->GetUniqueID());
         // V1 uses 48 bits; Double_t represents every hardware tick exactly.
         pulse->SetTime(raw->GetTimestamp64());
         pulse->SetGeo(raw->GetGeo());
         pulse->SetCh(raw->GetCh());
         pulse->SetOffset(raw->GetOffset());

         pulse->Validate();
         if (tpcPad) pulse->SetXZ(tpcPad->X(), tpcPad->Y());
         if (ssdPad) pulse->SetXYZ(ssdPad->GetOriginalX(), ssdPad->GetOriginalY(), ssdPad->GetOriginalZ());
         if ((tpcPad && tpcPad->IsBad()) || (ssdPad && ssdPad->IsBad())) {
            pulse->SetQualityBit(TCatPulseShape::kInvalid);
            pulse->SetQualityBit(TCatPulseShape::kBadPad);
         }

         const Int_t nSample = raw->GetNumSample();

         Short_t *adc = raw->GetSample();

         for (Int_t i = 0;i < nSample;++i) {
            pulse->AddSample(adc[i], raw->GetClock()[i]);
         }
         if (nSample > 0) {
            const auto peak = std::max_element(adc, adc + nSample);
            pulse->SetMaxSample(*peak);
            pulse->SetMaxSampleOffset(raw->GetClock()[peak - adc]);
         }
      }
   }
}
