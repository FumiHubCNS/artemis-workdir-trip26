/* $Id:$ */
/**
 * @file   TCribSSDPulseFinder.h
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#ifndef TCRIBSSDPULSEFINDER_H
#define TCRIBSSDPULSEFINDER_H

#include <TProcessor.h>
#include "TTpcStaticGasProperty.h"
#include "TConverterBase.h"

namespace art {
   class TCribSSDPulseFinder;

}
class TF1;
class TClonesArray;

class art::TCribSSDPulseFinder  : public TProcessor {

public:
   TCribSSDPulseFinder();
   ~TCribSSDPulseFinder();

   virtual void Init(TEventCollection *col);
   virtual void Process();

protected:
   TClonesArray **fInput; //!
   TClonesArray  *fOutput; //!

   StringVec_t fInputColName;
   TString     fOutputColName;

   InputInfo<TTpcStaticGasProperty> fTpcGasProp;
   InputInfo<TClonesArray,TConverterBase> fGainShiftPrm;

   Bool_t      fSavePulse;
   Float_t fRisingThreshold;
   Float_t fFallingThreshold;
   Int_t   fMaxLength;
   Int_t   fPrePulse;
   Int_t   fPostPulse;
   Bool_t  fIsSparse;
   FloatVec_t fOffsetRange;
   Double_t fClockPeriod;
   Int_t fTime2Drift;
   Int_t fNumSampleForBaseline;
   Bool_t fDoKeepInvalid;

   Parameter<Int_t> fNumAvgPoints;

   TF1 *fFunChargeRiseCompensation; //!
   DoubleVec_t fChargeRiseCompensation;
   
   ClassDef(TCribSSDPulseFinder,1);
};
#endif // end of #ifdef TCRIBSSDPULSEFINDER_H
