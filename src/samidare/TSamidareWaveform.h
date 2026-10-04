#ifndef ART_TSAMIDAREWAVEFORM_H
#define ART_TSAMIDAREWAVEFORM_H

#include "TRawDataObject.h"
#include "TSamidareWaveformBuilder.h"

namespace art {

// TRawDataFadc field names and operations with a 64-bit timestamp.
// Independent of TRawDataFadc: its virtual GetTimestamp() returns UInt_t.
class TSamidareWaveform : public TRawDataObject {
public:
   TSamidareWaveform() = default;
   ~TSamidareWaveform() override = default;

   void SetFadcInfo(ULong64_t time, Int_t offset, UInt_t pat)
   { fTimestamp = time; fOffset = offset; fPattern = pat; }
   void Add(Int_t adc);
   Int_t GetNumSample() const { return fNumSample; }
   ULong64_t GetTimestamp() const { return fTimestamp; }
   Int_t GetOffset() const { return fOffset; }
   UInt_t GetPattern() const { return fPattern; }
   Short_t &operator[](int idx) { return fADC[idx]; }
   const Short_t &operator[](int idx) const { return fADC[idx]; }
   Short_t *GetSample() { return fADC; }
   const Short_t *GetSample() const { return fADC; }
   UShort_t *GetClock() { return fClock; }
   const UShort_t *GetClock() const { return fClock; }
   bool HasStart() const { return !(fPattern & samidare::kMissingStart); }

   void Assign(const samidare::TWaveformGroup &group, std::size_t ch);
   void Clear(Option_t *opt = "") override;
   void Copy(TObject &obj) const override;

protected:
   static constexpr Int_t kMaxSample = 10000;
   Int_t fNumSample = 0;
   Short_t fADC[kMaxSample] = {}; //[fNumSample]
   UShort_t fClock[kMaxSample] = {}; //[fNumSample]
   ULong64_t fTimestamp = 0; // First observed sample, including missing-start waveforms.
   Int_t fOffset = 0;
   UInt_t fPattern = 0;

   ClassDefOverride(TSamidareWaveform, 3)
};

} // namespace art

#endif
