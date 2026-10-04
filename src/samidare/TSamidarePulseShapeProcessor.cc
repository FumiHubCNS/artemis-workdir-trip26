#include "TSamidarePulseShapeProcessor.h"

#include "TCategorizedData.h"
#include "TCatPulseShape.h"
#include "TSamidareWaveform.h"

#include "TClonesArray.h"
#include "TObjArray.h"

ClassImp(art::TSamidarePulseShapeProcessor)

art::TSamidarePulseShapeProcessor::TSamidarePulseShapeProcessor()
{
   StringVec_t defInput;
   defInput.push_back("catdata");

   RegisterInputCollection("InputCollection", "input categorized data", fInputColName, defInput);
   RegisterOutputCollection("OutputCollection", "output pulse shape collection", fOutputColName, TString("pulse"));
   RegisterProcessorParameter("CatID", "category ID", fCatID,60);
}

art::TSamidarePulseShapeProcessor::~TSamidarePulseShapeProcessor()
{
   delete fOutput;
}

void art::TSamidarePulseShapeProcessor::Init(TEventCollection *col)
{
   fCategorized = nullptr;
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
         auto *raw = dynamic_cast<TSamidareWaveform *>(types->At(iHit));

         if (!raw) continue;

         auto *pulse = static_cast<TCatPulseShape *>(fOutput->ConstructedAt(fOutput->GetEntriesFast()));
         pulse->SetID(raw->GetDetID());
         pulse->SetAuxID(raw->GetUniqueID());
         pulse->SetTime(raw->GetTimestamp());
         pulse->SetGeo(raw->GetGeo());
         pulse->SetCh(raw->GetCh());
         pulse->SetOffset(raw->GetOffset());

         pulse->Validate();

         const Int_t nSample = raw->GetNumSample();

         Short_t *adc = raw->GetSample();

         for (Int_t i = 0;i < nSample;++i) {
            pulse->AddSample(adc[i]);
         }
      }
   }
}
