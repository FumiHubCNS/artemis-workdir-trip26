#ifndef ART_TSAMIDAREPULSESHAPEPROCESSOR_H
#define ART_TSAMIDAREPULSESHAPEPROCESSOR_H

#include "TProcessor.h"

class TClonesArray;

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

   Int_t fCatID;
   Int_t fDataType;

   TCategorizedData **fCategorized = nullptr; //!
   TClonesArray *fOutput = nullptr; //!

   ClassDef(TSamidarePulseShapeProcessor, 1)
};

} // namespace art

#endif
