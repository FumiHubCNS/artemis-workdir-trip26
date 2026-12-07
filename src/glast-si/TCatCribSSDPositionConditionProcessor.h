/* @file TCatCribSSDPositionConditionProcessor.h
 * @brief generate position information for glast silicon detector
 *
 * @date Create        : 2023-08-14 18:34:00 JST
 * @author: Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 */

#ifndef INCLUDE_GUARD_UUID_34C3BF4B_B478_409A_9BFC_868C2F8CF60F
#define INCLUDE_GUARD_UUID_34C3BF4B_B478_409A_9BFC_868C2F8CF60F

#include "TProcessor.h"

namespace art {
   namespace h445 {
      class TCatCribSSDPositionConditionProcessor;
   }
   class TDetectorGeometryInfo;
}


class art::h445::TCatCribSSDPositionConditionProcessor : public TProcessor {
public:
   TCatCribSSDPositionConditionProcessor();
   virtual ~TCatCribSSDPositionConditionProcessor();

   virtual void Init(TEventCollection *col);

protected:
   OutputInfo<TClonesArray,TDetectorGeometryInfo> fGeometry;
//   Parameter<DoubleVec_t> fOffsetLeft;
//   Parameter<DoubleVec_t> fOffsetRight;
	 Parameter<Double_t> fDeadLayer;
	 Parameter<Int_t> fStripNumber;
   Parameter<Double_t> fWidth;
   Parameter<Int_t> fDirection;
   Parameter<Int_t> fIndependentVariable;
   Parameter<Int_t> fDeadLayerDirection;

   ClassDef(TCatCribSSDPositionConditionProcessor,1)
}; // end of TCatCribSSDPositionConditionProcessor

#endif // #ifndef INCLUDE_GUARD_UUID_34C3BF4B_B478_409A_9BFC_868C2F8CF60F}
