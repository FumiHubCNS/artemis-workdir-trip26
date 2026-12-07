#include "TSamidareRawDataFadc.h"
#include "TSamidarePulseShape.h"
#include "TBufferFile.h"
#include "TClonesArray.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <memory>

template<class T> std::unique_ptr<T> RoundTrip(T &value)
{
   TBufferFile output(TBuffer::kWrite);
   output.WriteObject(&value);
   TBufferFile input(TBuffer::kRead, output.Length(), output.Buffer(), false);
   return std::unique_ptr<T>(static_cast<T *>(input.ReadObjectAny(T::Class())));
}

int main()
{
   const ULong64_t timestamp = (1ULL << 63) + 123;
   art::TSamidareRawDataFadc raw;
   raw.SetFadcInfo64(timestamp, 7, 3);
   raw.Add(1234);
   raw.GetClock()[0] = 17;
   assert(dynamic_cast<art::TRawDataFadc *>(&raw));
   auto restoredRaw = RoundTrip(raw);
   assert(restoredRaw->GetTimestamp64() == timestamp);
   assert(restoredRaw->GetTimestamp() == 123);
   assert(restoredRaw->GetPattern() == 3);
   assert(restoredRaw->GetOffset() == 7);
   assert(restoredRaw->GetSample()[0] == 1234);
   assert(restoredRaw->GetClock()[0] == 17);
   art::TSamidareRawDataFadc rawCopy;
   raw.Copy(rawCopy);
   assert(rawCopy.GetTimestamp64() == timestamp);
   assert(rawCopy.GetNumSample() == 1 && rawCopy.GetClock()[0] == 17);
   rawCopy.Clear();
   assert(rawCopy.GetTimestamp64() == 0 && rawCopy.GetNumSample() == 0);
   art::TRawDataFadc &base = rawCopy;
   base.SetFadcInfo(456, 0, 0);
   assert(rawCopy.GetTimestamp64() == 456);

   art::TSamidarePulseShape pulse;
   pulse.SetAcquisitionTimestamp(timestamp);
   pulse.SetTime(12.5);
   pulse.AddSample(1234, 17);
   assert(dynamic_cast<art::TCatPulseShape *>(&pulse));
   auto restoredPulse = RoundTrip(pulse);
   assert(restoredPulse->GetAcquisitionTimestamp() == timestamp);
   assert(restoredPulse->GetTime() == 12.5);
   assert(restoredPulse->GetClock()[0] == 17);
   art::TSamidarePulseShape copy;
   pulse.Copy(copy);
   assert(copy.GetAcquisitionTimestamp() == timestamp);
   art::TCatPulseShape basePulse;
   pulse.Copy(basePulse);
   assert(basePulse.GetTime() == 12.5 && basePulse.GetClock()[0] == 17);
   copy.Clear();
   assert(copy.GetAcquisitionTimestamp() == 0);

   TClonesArray pulses("art::TSamidarePulseShape");
   pulse.Copy(*pulses.ConstructedAt(0));
   auto restoredArray = RoundTrip(pulses);
   auto *entry = dynamic_cast<art::TSamidarePulseShape *>(restoredArray->At(0));
   assert(entry && entry->GetAcquisitionTimestamp() == timestamp);
   restoredArray->Clear("C");
   entry = static_cast<art::TSamidarePulseShape *>(restoredArray->ConstructedAt(0));
   assert(entry->GetAcquisitionTimestamp() == 0);
}
