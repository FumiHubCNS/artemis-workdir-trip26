#ifndef ART_TSAMIDARERAWDATAFADC_H
#define ART_TSAMIDARERAWDATAFADC_H

#include "TRawDataFadc.h"

namespace art {

// Uses the standard FADC waveform storage without changing ARTEMIS's ABI.
class TSamidareRawDataFadc : public TRawDataFadc {
public:
   TSamidareRawDataFadc();
   ~TSamidareRawDataFadc() override = default;

   void SetFadcInfo(UInt_t time, Int_t offset, UInt_t pattern) override;
   void SetFadcInfo64(ULong64_t time, Int_t offset, UInt_t pattern);
   ULong64_t GetTimestamp64() const { return fTimestamp64; }
   void Add(Int_t adc) override;
   void Clear(const Option_t *opt = "") override;
   void Copy(TObject &obj) const override;

private:
   ULong64_t fTimestamp64 = 0;

   ClassDefOverride(TSamidareRawDataFadc, 1)
};

} // namespace art
#endif
