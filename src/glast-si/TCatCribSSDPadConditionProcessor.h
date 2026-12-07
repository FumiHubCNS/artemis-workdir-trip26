/* $Id:$ */
/**
 * @file   TCatCribSSDPadConditionProcessor.h
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#ifndef TCATCRIBSSDPADCONDITIONPROCESSOR_H
#define TCATCRIBSSDPADCONDITIONPROCESSOR_H

#include <TProcessor.h>

namespace art {
   class TCatCribSSDPadConditionProcessor;
   class TCatCribSSDPadArray;
}

class art::TCatCribSSDPadConditionProcessor  : public TProcessor {

public:
   TCatCribSSDPadConditionProcessor();
   virtual ~TCatCribSSDPadConditionProcessor();

   virtual void Init(TEventCollection *evt);

   virtual void SetPadType(Int_t type) { fPadType = type; }
   virtual TCatCribSSDPadArray* GetPadArray() { return fPads; }

protected:
   virtual void Construct();
   virtual void Construct01();

protected:
   Int_t fPadType;
   Int_t fNumPads;
   TString fName; // name of output
   TCatCribSSDPadArray *fPads;  //!->
   IntVec_t fBads; // bad channels
   IntVec_t fLowGains; // low gain channels

	 Double_t fDeadLayer;
	 Int_t fStripNumber;
   Double_t fWidth;
   Int_t fDirection;
   Int_t fIndependentVariable;
   Int_t fDeadLayerDirection;

   Double_t fX; // x position of center
	 Double_t fY; // y position of center
	 Double_t fZ; // y position of center

   ClassDef(TCatCribSSDPadConditionProcessor,1); // pad condition processor
};
#endif // end of #ifdef TCATCRIBSSDPADCONDITIONPROCESSOR_H
