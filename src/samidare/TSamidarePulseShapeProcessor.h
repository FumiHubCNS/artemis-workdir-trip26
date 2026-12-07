#ifndef ART_TSAMIDAREPULSESHAPEPROCESSOR_H
#define ART_TSAMIDAREPULSESHAPEPROCESSOR_H

#include "TProcessor.h"

class TClonesArray;
class TObjArray;

namespace art {

class TCategorizedData;

class TSamidarePulseShapeProcessor : public TProcessor {
public:
   TSamidarePulseShapeProcessor();
   ~TSamidarePulseShapeProcessor() override;

   void Init(TEventCollection *col) override;
   void Process() override;

private:
   StringVec_t fInputColName;
   TString fOutputColName;
   TString fReadoutPadName;
   TObjArray *fPads = nullptr; //! borrowed condition data

   Int_t fCatID;
   Int_t fDataType;

   TCategorizedData **fCategorized = nullptr; //!
   TClonesArray *fOutput = nullptr; //!

   ClassDefOverride(TSamidarePulseShapeProcessor, 2)
};

} // namespace art

#endif
