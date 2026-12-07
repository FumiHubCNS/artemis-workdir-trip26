/* @file TCatmEnergyCorrectionInMaterial.cc
 * @brief energy correction in material using range table 
 *
 * @date Create        : 2023-08-14 18:35:00 JST
 * @author: Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 */
#include "TCatmEnergyCorrectionInMaterial.h"
#include "TCatPulseShape.h"
#include "TCatTpcTrack.h"
#include "TRangeTableHelper.h"
#include "TDetectorGeometryInfo.h"
#include "TDataObject.h"
#include "TMath.h"
#include "TArtSystemOfUnit.h"
ClassImp(art::TCatmEnergyCorrectionInMaterial)

using art::TCatmEnergyCorrectionInMaterial;
using TArtSystemOfUnit::um;


TCatmEnergyCorrectionInMaterial::TCatmEnergyCorrectionInMaterial()
{

   fRangeTableIntermediateMaterial.SetDoAuto(true);
   fRangeTableMaterial.SetDoAuto(true);
   fInputCharge.SetDoAuto(true);
   fInputTrack.SetDoAuto(true);
   fOutputCharge.SetDoAuto(false);

   Register(fRangeTableMaterial("MaterialRangeTable","name of range table for material","rangeTable"));
   Register(fRangeTableIntermediateMaterial("IntermediateMaterialRangeTable","name of range table for intermidiate material","rangeTable"));
   Register(fInputCharge("InputCharge","name of charge to be corrected","inputCharge"));
   Register(fOutputCharge("OutputCharge","name of corrected charge output","outputCharge"));
   Register(fInputTrack("InputTrack","name of optional track to be considered","inputTrack"));
   Register(fThickness("Thickness","material thickness",0.0));
   Register(fDistance("Distance","distance between si and material",0.0));
   Register(kFlag("IntermidiateMode","select intermidiate mode (default 0)",0));
}

TCatmEnergyCorrectionInMaterial::~TCatmEnergyCorrectionInMaterial()
{
}

void TCatmEnergyCorrectionInMaterial::Init(TEventCollection *col)
{
   if (!fInputCharge->GetClass()->InheritsFrom(TDataObject::Class())) {
      SetStateError(Form("%s does not inherits from %s",fInputCharge.Value().Data(),TDataObject::Class_Name()));
      return;
   }
   
   fOutputCharge.SetData(new TClonesArray(fInputCharge->GetClass()));
   col->Add(fOutputCharge.Value(),fOutputCharge.fData,fOutputIsTransparent);
}

void TCatmEnergyCorrectionInMaterial::Process()
{
   fOutputCharge->Clear("C");
   if (!fInputTrack->GetEntriesFast()) return;
   const TVector3& trackDirection = dynamic_cast<TCatTpcTrack*>(fInputTrack->UncheckedAt(0))->GetDirection();

   for (int i = 0, n = fInputCharge->GetEntriesFast(); i < n; ++i) {
      TDataObject *input = dynamic_cast<TDataObject*>(fInputCharge->UncheckedAt(i));
      Double_t charge = dynamic_cast<TCatPulseShape*>(input)->GetCharge();
      Double_t x = dynamic_cast<TCatPulseShape*>(input)->GetX();
      const TVector3 materialDirection(x/TMath::Abs(x),0,0);
      const double material = fThickness; 
      const double distance  = fDistance; 
      const double thickness = material / TMath::Abs(materialDirection.Dot(trackDirection)/(materialDirection.Mag()*trackDirection.Mag()));
      const double defaultstep = 0.1 * um;
      const int nstep = TMath::CeilNint(thickness / defaultstep);
      const double step = thickness / nstep;

			if(kFlag == 1){
				const double length = distance / TMath::Abs(materialDirection.Dot(trackDirection)/(materialDirection.Mag()*trackDirection.Mag()));
				const double dq = fRangeTableIntermediateMaterial->R2E( length + fRangeTableIntermediateMaterial->E2R(charge) ) - charge;
      	for (int istep = 0; istep < nstep; ++istep) {
				   Double_t range = fRangeTableMaterial->E2R(charge+dq);
      	   charge += fRangeTableMaterial->R2DE(range) * step;
      	}

			}else if(kFlag == 0){
      	for (int istep = 0; istep < nstep; ++istep) {
      	   Double_t range = fRangeTableMaterial->E2R(charge);
      	   charge += fRangeTableMaterial->R2DE(range) * step;
      	}
			}

      TObject *obj = fOutputCharge->ConstructedAt(fOutputCharge->GetEntriesFast());
      input->Copy(*obj);
      dynamic_cast<TCatPulseShape*>(obj)->SetCharge(charge);
   }
}


   
