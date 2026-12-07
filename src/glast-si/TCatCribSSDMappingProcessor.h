/* $Id:$ */
/**
 * @file   TCatCribSSDMappingProcessor.h
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#ifndef TCATCRIBSSDMAPPINGPROCESSOR_H
#define TCATCRIBSSDMAPPINGPROCESSOR_H

#include <TProcessor.h>

#include <TCatCribSSDPadArray.h>

class TClonesArray;


namespace art {
   class TCategorizedData;
   class TCatCribSSDMappingProcessor;
   class TCatCribSSDPadArray;
}

class art::TCatCribSSDMappingProcessor  : public art::TProcessor {

public:
   TCatCribSSDMappingProcessor();
   ~TCatCribSSDMappingProcessor();

   virtual void Init(art::TEventCollection *col);
   virtual void Process();

protected:
   StringVec_t fInputColName;
   TString     fOutputColName;
   TCategorizedData **fCategorized; //!
   TClonesArray        *fCATHit;
   Int_t       fCatID;
   TCatCribSSDPadArray *fPads; //!
   TString fReadoutPadName;


   FloatVec_t fBeamRegion; // x coordinate of beam region: default (-18,18)
   Int_t fSelectIf; // select recoil if 1 or beam if 0
   
   Int_t fMaxDetID; // max id of detector: default 415 (for type 2 readout pad)

   ClassDef(TCatCribSSDMappingProcessor,1)
};
#endif // end of #ifdef TCATCRIBSSDMAPPINGPROCESSOR_H
