/* $Id:$ */
/**
 * @file   TBeamReadoutPadConditionProcessor.h
 * @date   Created : Mar 20, 2013 20:20:37 JST
 *   Last Modified : 2022-01-31 22:15:17 JST (endo)
 * @author Shinsuke OTA <ota@cns.s.u-tokyo.ac.jp>
 *  
 *  
 *    Copyright (C)2013
 */
#ifndef TBEAMREADOUTPADCONDITIONPROCESSOR_H
#define TBEAMREADOUTPADCONDITIONPROCESSOR_H

#include <TProcessor.h>

namespace art {
   class TBeamReadoutPadConditionProcessor;
   class TCatReadoutPadArray;
}

class art::TBeamReadoutPadConditionProcessor  : public TProcessor {

public:
   TBeamReadoutPadConditionProcessor();
   virtual ~TBeamReadoutPadConditionProcessor();

   virtual void Init(TEventCollection *evt);

   virtual void SetPadType(Int_t type) { fPadType = type; }
   virtual TCatReadoutPadArray* GetPadArray() { return fPads; }

protected:
   virtual void Construct();
   virtual void Construct01();
   virtual void Construct02();
   virtual void Construct_M01();
   virtual void Construct_Mini();
   virtual void Construct_MiniV2();
   void Construct_Modules();

protected:
   Int_t fPadType;  // type of pad configuration
   Int_t fNumPads; // number of pads
   TString fName; // name of output
   TCatReadoutPadArray *fPads;  //!->

   IntVec_t fBads; // bad channels
   IntVec_t fLowGains; // low gain channels

   Double_t fGap; // full width of gap between two pads
   IntVec_t fModuleFlipX;
   std::vector<double> fModuleOffsetX, fModuleOffsetZ;
   
   ClassDef(TBeamReadoutPadConditionProcessor,2); // pad condition processor
};
#endif // end of #ifdef TBEAMREADOUTPADCONDITIONPROCESSOR_H
