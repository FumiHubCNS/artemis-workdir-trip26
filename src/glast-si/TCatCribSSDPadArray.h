/* $Id:$ */
/**
 * @file   TCatCribSSDPadArray.h
 * @date   Created : 2022-11-03 02:23:00 JST 
 * @author Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 *
 *   Copyright (C)2022
 */
#ifndef TCATCRIBSSDPADARRAY_H
#define TCATCRIBSSDPADARRAY_H

#include <TObjArray.h>
#include <vector>

class TH2Poly;
namespace art {
   class TCatCribSSDPadArray;
   class TCatCribSSDPad;
}

class art::TCatCribSSDPadArray  : public TObjArray {

public:
   TCatCribSSDPadArray();
   ~TCatCribSSDPadArray();
   virtual void Add(TCatCribSSDPad* pad) { TObjArray::Add((TObject*)pad); }

   TH2Poly *CreateHist(const char *name, const char *title,
                       Double_t xmin, Double_t xmax,
                       Double_t ymin, Double_t ymax,
                       Bool_t doFillID = kFALSE) const;

   virtual void SetBads(const std::vector<Int_t> &bads);
   virtual void SetLowGains(const std::vector<Int_t> &lowGains);

   virtual const std::vector<Int_t>& Bads() { return fBads; }
   virtual const std::vector<Int_t>& LowGains() { return fLowGains; }

protected:
   virtual void Add(TObject *obj) { TObjArray::Add(obj); }

   std::vector<Int_t> fBads; //
   std::vector<Int_t> fLowGains; //

   ClassDef(TCatCribSSDPadArray,1); // an array of readout pads
};
#endif // end of #ifdef TCATCRIBSSDPADARRAY_H
