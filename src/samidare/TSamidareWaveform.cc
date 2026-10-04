#include "TSamidareWaveform.h"

#include <stdexcept>

ClassImp(art::TSamidareWaveform)

void art::TSamidareWaveform::Clear(Option_t *opt)
{
   TRawDataObject::Clear(opt);
   fNumSample = 0;
   fTimestamp = 0;
   fOffset = 0;
   fPattern = 0;
}

void art::TSamidareWaveform::Copy(TObject &obj) const
{
   if (&obj == this) return;
   auto *waveform = dynamic_cast<TSamidareWaveform *>(&obj);
   if (!waveform) throw std::invalid_argument("TSamidareWaveform::Copy: incompatible destination");
   *waveform = *this;
}

void art::TSamidareWaveform::Add(Int_t adc)
{
   if (fNumSample >= kMaxSample)
      throw std::length_error("TSamidareWaveform::Add: sample capacity exceeded");
   fADC[fNumSample] = adc;
   fClock[fNumSample] = fNumSample;
   ++fNumSample;
}

void art::TSamidareWaveform::Assign(const samidare::TWaveformGroup &group,
                                   std::size_t ch)
{
   const auto &adc = group.adc.at(ch);
   if (adc.size() != group.sampleNumbers.size() || adc.size() != group.timestamps.size())
      throw std::invalid_argument("TSamidareWaveform::Assign: inconsistent sample counts");
   if (adc.size() > 256)
      throw std::length_error("TSamidareWaveform::Assign: waveform exceeds 256 samples");

   Clear();
   SetSegInfo(group.key.boardId, group.key.chip, static_cast<Int_t>(ch));
   SetFadcInfo(group.timestamps.empty() ? 0 : group.timestamps.front(), 0, group.quality);
   for (std::size_t i = 0; i < adc.size(); ++i) {
      Add(adc[i]);
      fClock[i] = group.sampleNumbers[i];
   }
}
