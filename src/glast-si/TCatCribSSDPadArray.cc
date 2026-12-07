/* $Id:$ */
/**
 * @file   TCatCribSSDPadArray.cc
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#include "TCatCribSSDPadArray.h"
#include "TCatCribSSDPad.h"
#include <TH2Poly.h>
ClassImp(art::TCatCribSSDPadArray);

using art::TCatCribSSDPadArray;


TCatCribSSDPadArray::TCatCribSSDPadArray()
{
}
TCatCribSSDPadArray::~TCatCribSSDPadArray()
{
}

TH2Poly *TCatCribSSDPadArray::CreateHist(const char *name, const char *title,
                                         Double_t xmin, Double_t xmax,
                                         Double_t ymin, Double_t ymax,
                                         Bool_t doFillID) const
{
   TH2Poly* hist = new TH2Poly(name,title,xmin,xmax,ymin,ymax);
   Int_t nPads = GetEntriesFast();
   for (Int_t iPad = 0; iPad != nPads; iPad++) {
      TCatCribSSDPad *pad = (TCatCribSSDPad*) At(iPad);
      hist->AddBin(pad->GetNumPoints(),pad->VertexX(),pad->VertexY());
   }
   if (doFillID) {
      for (Int_t iPad = 0; iPad != nPads; iPad++) {
         TCatCribSSDPad *pad = (TCatCribSSDPad*) At(iPad);
         hist->Fill(pad->X(),pad->Y(),iPad);
      }
   }
   return hist;
}

void TCatCribSSDPadArray::SetBads(const std::vector<Int_t>& bads)
{
   std::copy(bads.begin(),bads.end(),back_inserter(fBads));
}

void TCatCribSSDPadArray::SetLowGains(const std::vector<Int_t>& lowGains)
{
   std::copy(lowGains.begin(),lowGains.end(),back_inserter(fLowGains));
}


      
