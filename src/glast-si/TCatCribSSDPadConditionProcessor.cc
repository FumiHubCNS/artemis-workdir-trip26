/* $Id:$ */
/**
 * @file   TCatCribSSDPadConditionProcessor.cc
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#include "TCatCribSSDPadConditionProcessor.h"
#include "TCatCribSSDPadArray.h"
#include "TCatCribSSDPad.h"
#include <TObjArray.h>
#include <TMath.h>
#include <TArtSystemOfUnit.h>

using art::TCatCribSSDPadConditionProcessor;
using TArtSystemOfUnit::deg;

TCatCribSSDPadConditionProcessor::TCatCribSSDPadConditionProcessor()
   : fPads(NULL)
{
	 RegisterProcessorParameter("Type","Type 1: CAT-M SSD",fPadType,1);
   RegisterOutputCollection("OutputName","name of pad condition",fName,TString("glastPad"));
   RegisterProcessorParameter("Bads","list of bad channels",fBads,IntVec_t());
   RegisterProcessorParameter("LowGains","list of low gain channels",fLowGains,IntVec_t());

	 RegisterProcessorParameter("DeadLayer","dead layer thickness [mm]",fDeadLayer,1.5);
	 RegisterProcessorParameter("DeadLayerDirection","dead layer direction",fDeadLayerDirection,0);
	 RegisterProcessorParameter("StripNumber","Specify the number of strips per 1 si detector",fStripNumber,8);
	 RegisterProcessorParameter("Width","Specify the sensitive area of the detector (1 Dimension) [mm]",fWidth,93.0);
	 RegisterProcessorParameter("Direction","Upstream side has younger ID : -1 . Upstream side has older ID : 1",fDirection,-1);
	 RegisterProcessorParameter("IndependentVariable","Specify the direction in which the strips are aligned",fIndependentVariable,2);

}
TCatCribSSDPadConditionProcessor::~TCatCribSSDPadConditionProcessor()
{
   if (fPads) delete fPads;
}

void TCatCribSSDPadConditionProcessor::Init(TEventCollection *col)
{
   TCatCribSSDPad* pad = NULL;
   fPads = new TCatCribSSDPadArray;
   Construct();
   fPads->SetName(fName);
   fPads->SetBads(fBads);
   fPads->SetLowGains(fLowGains);
   for (Int_t i = 0, n = fBads.size(); i < n; ++i) {
      Int_t id = fBads[i];
      if ((pad = dynamic_cast<TCatCribSSDPad*>(fPads->UncheckedAt(id)))) {
         pad->SetStatus(TCatCribSSDPad::kBad);
      }
   }
   for (Int_t i = 0, n = fLowGains.size(); i < n; ++i) {
      Int_t id = fLowGains[i];
      if ((pad = dynamic_cast<TCatCribSSDPad*>(fPads->UncheckedAt(id)))) {
         pad->SetStatus(TCatCribSSDPad::kLowGain);
      }
   }
   col->AddInfo(fName,fPads,fOutputIsTransparent);
}

void TCatCribSSDPadConditionProcessor::Construct()
{
   switch(fPadType) {
   case 1:
      Construct01();
      fPads->SetUniqueID(1);
      break;
   default:
      break;
   }
}



void TCatCribSSDPadConditionProcessor::Construct01()
{

	Double_t fCenter[12][3] = {
		{-255., 54.,-42.55},{-255., 54.,65.45},{-255., 54.,168.45},
		{-255.,-54.,-42.55},{-255.,-54.,65.45},{-255.,-54.,168.45},
		{ 255., 54.,-42.55},{ 255., 54.,65.45},{ 255., 54.,168.45},
		{ 255.,-54.,-42.55},{ 255.,-54.,65.45},{ 255.,-54.,168.45}
	};

	Int_t n1 = sizeof(fCenter) / sizeof(fCenter[0]);
	//Int_t n2 = sizeof(fCenter[0]) / sizeof(fCenter[0][0]);
	
	const Double_t fHalfWidth = fWidth/2.0;
	const Double_t fStripWidth = fWidth/fStripNumber;

	Double_t padX = 0.0;
	Double_t padY = 0.0;

  bool fFlag = true;

	fNumPads = n1 * fStripNumber;
	fPads->Expand(fNumPads);
  
	Int_t fLongitudinalDirection = 3 - fDeadLayerDirection - fDirection;

	if(fDirection > fLongitudinalDirection ){fFlag = false;}

	Int_t kid = 0;

	for (Int_t i = 0; i < n1; ++i) {
		for (Int_t j = 0; j < fStripNumber; ++j) {
			
			Int_t fDeadLayerDirectionX = 0;
			Int_t fDeadLayerDirectionY = 0;
			Int_t fDeadLayerDirectionZ = 0;
			
			Double_t pos = fCenter[i][fIndependentVariable] + fDirection * fHalfWidth - fDirection * ( j + 0.5 ) * fStripWidth;
			
			if(fIndependentVariable==0){
				fX = pos;
				fY = fCenter[i][1];
				fZ = fCenter[i][2];
			}else if(fIndependentVariable==1){
				fX = fCenter[i][0];
				fY = pos;
				fZ = fCenter[i][2];
			}else if(fIndependentVariable==2){	
				fX = fCenter[i][0];
				fY = fCenter[i][1];
				fZ = pos;
			}

			//info->SetDeadLayer(fDeadLayer);

			if(fDeadLayerDirection==0){
				fDeadLayerDirectionX = fX/TMath::Abs(fX);
				padX = fX;
				padY = fZ;
			}else if(fDeadLayerDirection==1){
				fDeadLayerDirectionY = fY/TMath::Abs(fY);
				padX = fX;
				padY = fZ;
			}else if(fDeadLayerDirection==2){
				fDeadLayerDirectionZ = fZ/TMath::Abs(fZ);
				padX = fX;
				padY = fY;
			}
			
			TVector2 vertex[5] = {
				TVector2(-fStripWidth/2,-fStripWidth/2),
				TVector2( fStripWidth/2,-fStripWidth/2),
				TVector2( fStripWidth/2, fStripWidth/2),
				TVector2(-fStripWidth/2, fStripWidth/2),
				TVector2(-fStripWidth/2,-fStripWidth/2)
			};

			Double_t x[5], y[5];
			for (Int_t k=0; k!=5; k++) {
				//vertex[k] = vertex[k].Rotate(45);
				x[k] = vertex[k].X()+padX - (fX/TMath::Abs(fX))*(fStripWidth/2)*(fY/TMath::Abs(fY));
				y[k] = vertex[k].Y()+padY;
			}

			Int_t neighbor[4] = {0,0,0,0};

			if (fFlag == false){
				fPads->AddAt(new TCatCribSSDPad(kid,5,padY,padX,y,x,fStripWidth,4,neighbor,fX,fY,fZ),kid);
			}else{
				fPads->AddAt(new TCatCribSSDPad(kid,5,padX,padY,x,y,fStripWidth,4,neighbor,fX,fY,fZ),kid);
			}

			kid+=1;

		}
	}
	return;
/*
	const Double_t radius = side * sqrt(3)/2.*5.*2/3.;
	for (Int_t i = 0, n = fPads->GetEntriesFast(); i < n; ++i) {
		std::vector<Int_t> neighbors;
		TCatCribSSDPad *pd
		uuad1 = dynamic_cast<TCatCribSSDPad*>(fPads->UncheckedAt(i));
		fd
		uuor (Int_t j = 0; j < n; ++j) {
			id
			uuf (i == j) continue;
			Td
			uuCatCribSSDPad *pad2 = dynamic_cast<TCatCribSSDPad*>(fPads->UncheckedAt(j));
			Dd
			uuouble_t distance = pad1->Distance(*pad2);
			id
			uuf (distance < radius) {
				nd
				uueighbors.push_back(j);
			}d
			uu
		}d
		uu
		pd
		uuad1->SetNeighbors(neighbors);
	}
*/
}

