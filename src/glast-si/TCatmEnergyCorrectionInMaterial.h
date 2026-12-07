/* @file TCatmEnergyCorrectionInMaterial.h
 * @brief energy correction in material with range table
 *
 * @date Create        : 2023-08-14 28:36:00 JST
 * @author: Fumitaka ENDO <fendo@cns.s.u-tokyo.ac.jp>
 */

#ifndef INCLUDE_GUARD_UUID_482f3cb8_9db9_4588_8e63_318c8fc22ae8 
#define INCLUDE_GUARD_UUID_482f3cb8_9db9_4588_8e63_318c8fc22ae8 

#include "TProcessor.h"

namespace art {
   class TCatmEnergyCorrectionInMaterial;
   class TRangeTableHelper;
   class TCatPulseShape;
   class TCatTpcTrack;
}


class art::TCatmEnergyCorrectionInMaterial : public TProcessor {
public:
   TCatmEnergyCorrectionInMaterial();
   virtual ~TCatmEnergyCorrectionInMaterial();

   virtual void Init(TEventCollection *col);
   virtual void Process();

protected:
   InputInfo<TRangeTableHelper> fRangeTableMaterial;
   InputInfo<TRangeTableHelper> fRangeTableIntermediateMaterial ;
   InputData<TClonesArray,TCatPulseShape> fInputCharge;
   InputData<TClonesArray,TCatTpcTrack> fInputTrack;
   OutputData<TClonesArray,TCatPulseShape> fOutputCharge;
   Parameter<Double_t> fThickness;
   Parameter<Double_t> fDistance;
   Parameter<Int_t> kFlag;
   
   
   ClassDef(TCatmEnergyCorrectionInMaterial,1)
}; // end of TCatmEnergyCorrectionInMaterial

#endif // #ifndef INCLUDE_GUARD_UUID_1ED4A925_8BAF_42EC_9842_F70E503AAE3A}
