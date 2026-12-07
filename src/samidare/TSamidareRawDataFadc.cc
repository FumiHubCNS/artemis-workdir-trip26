#include "TSamidareRawDataFadc.h"

#include <algorithm>
#include <stdexcept>

ClassImp(art::TSamidareRawDataFadc)

art::TSamidareRawDataFadc::TSamidareRawDataFadc()
{
   std::fill_n(fADC, kMaxSample, 0);
   std::fill_n(fClock, kMaxSample, 0);
   Clear();
}

void art::TSamidareRawDataFadc::SetFadcInfo(UInt_t time, Int_t offset, UInt_t pattern)
{
   SetFadcInfo64(time, offset, pattern);
}

void art::TSamidareRawDataFadc::SetFadcInfo64(ULong64_t time, Int_t offset, UInt_t pattern)
{
   // The inherited 32-bit API exposes the low word for legacy consumers.
   TRawDataFadc::SetFadcInfo(static_cast<UInt_t>(time), offset, pattern);
   fTimestamp64 = time;
}

void art::TSamidareRawDataFadc::Add(Int_t adc)
{
   if (fNumSample >= kMaxSample)
      throw std::length_error("TSamidareRawDataFadc: sample capacity exceeded");
   TRawDataFadc::Add(adc);
}

void art::TSamidareRawDataFadc::Clear(const Option_t *opt)
{
   TRawDataFadc::Clear(opt);
   SetFadcInfo64(0, 0, 0);
}

void art::TSamidareRawDataFadc::Copy(TObject &obj) const
{
   if (&obj == this) return;
   auto *raw = dynamic_cast<TSamidareRawDataFadc *>(&obj);
   if (!raw) throw std::invalid_argument("TSamidareRawDataFadc::Copy: incompatible destination");
   TRawDataObject::Copy(obj);
   raw->SetFadcInfo64(fTimestamp64, fOffset, fPattern);
   raw->fNumSample = fNumSample;
   std::copy_n(fADC, fNumSample, raw->fADC);
   std::copy_n(fClock, fNumSample, raw->fClock);
}
