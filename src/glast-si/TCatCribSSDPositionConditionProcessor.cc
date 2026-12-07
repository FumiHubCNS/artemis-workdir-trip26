/* @file TCatCribSSDPositionConditionProcessor.cc
 * @brief generate position information of glast silicon
 *
 * @date Create        : 2023-08-14 18:33:00 JST
 * @author: Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 */


#include "TCatCribSSDPositionConditionProcessor.h"

#include "TDetectorGeometryInfo.h"

using art::h445::TCatCribSSDPositionConditionProcessor;

ClassImp(art::h445::TCatCribSSDPositionConditionProcessor)


TCatCribSSDPositionConditionProcessor::TCatCribSSDPositionConditionProcessor()
{
   Register(fGeometry("OutputName","name of output information","glastPos"));
   Register(fDeadLayer("DeadLayer","dead layer thickness [mm]",1.5));
   Register(fDeadLayerDirection("DeadLayerDirection","dead layer direction",0));
   Register(fStripNumber("StripNumber","Specify the number of strips per 1 si detector",8));
   Register(fWidth("Width","Specify the sensitive area of the detector (1 Dimension) [mm]",93.0));
   Register(fDirection("Direction","Upstream side has younger ID : -1 . Upstream side has older ID : 1",-1));
   Register(fIndependentVariable("IndependentVariable","Specify the direction in which the strips are aligned",2));

}


TCatCribSSDPositionConditionProcessor::~TCatCribSSDPositionConditionProcessor()
{
}

void TCatCribSSDPositionConditionProcessor::Init(TEventCollection *col)
{
   fGeometry.SetData(new TClonesArray(TDetectorGeometryInfo::Class()));
	 Double_t fCenter[12][3] = {{-255,46.5,-93},{-255,46.5,0},{-255,46.5,93},{-255,-46.5,-93},{-255,-46.5,0},{-255,-46.5,93},{255,-46.5,-93},{255,-46.5,0},{-255,-46.5,93},{255,-46.5,-93},{255,-46.5,0},{255,-46.5,93}};
	 Int_t n1 = sizeof(fCenter) / sizeof(fCenter[0]);
	 Int_t n2 = sizeof(fCenter[0]) / sizeof(fCenter[0][0]);

	 const Double_t fHalfWidth = fWidth/2.0;
	 const Double_t fStripWidth = fWidth/fStripNumber;

   Int_t k=0;

	 for (Int_t i = 0; i < n1; ++i) {
		 for (Int_t j = 0; j < fStripNumber; ++j) {

				Int_t fDeadLayerDirectionX = 0;
				Int_t fDeadLayerDirectionY = 0;
				Int_t fDeadLayerDirectionZ = 0;

				TDetectorGeometryInfo *info = static_cast<TDetectorGeometryInfo*>(fGeometry->ConstructedAt(k));
				Double_t pos = fCenter[i][fIndependentVariable] + fDirection * fHalfWidth - fDirection * ( j + 0.5 ) * fStripWidth;

				if(fIndependentVariable==0){
					info->SetX(pos);
					info->SetY(fCenter[i][1]);
					info->SetZ(fCenter[i][2]);
				}else if(fIndependentVariable==1){
					info->SetX(fCenter[i][0]);
					info->SetY(pos);
					info->SetZ(fCenter[i][2]);
				}else if(fIndependentVariable==2){	
					info->SetX(fCenter[i][0]);
					info->SetY(fCenter[i][1]);
					info->SetZ(pos);
				}

				info->SetID(k);
				info->SetDeadLayer(fDeadLayer);

				if(fDeadLayerDirection==0){
					fDeadLayerDirectionX = fCenter[i][0]/TMath::Abs(fCenter[i][0]);
				}else if(fDeadLayerDirection==1){
					fDeadLayerDirectionY = fCenter[i][1]/TMath::Abs(fCenter[i][1]);
				}else if(fDeadLayerDirection==2){
					fDeadLayerDirectionZ = fCenter[i][2]/TMath::Abs(fCenter[i][2]);
				}

				info->SetDeadLayerDirecion(fDeadLayerDirectionX,fDeadLayerDirectionY,fDeadLayerDirectionZ);
				//std::cout << info->X() << " " << info->Y() << " "<< info->Z() << std::endl;
				k+=1;
		 }
	 }
   fGeometry->SetName(fGeometry.Value());
   col->AddInfo(fGeometry.Value(),fGeometry.fData,fOutputIsTransparent);
   Info("Init","Geometry info for glast is added : %s",fGeometry.Value().Data());
}
