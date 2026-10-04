#include "TSamidareWaveform.h"
ClassImp(art::TSamidareWaveform)

void art::TSamidareWaveform::Assign(const samidare::TWaveformGroup &group, std::size_t ch)
{
   boardId = group.key.boardId;
   chip = group.key.chip;
   channel = static_cast<UChar_t>(ch);
   quality = group.quality;
   firstTimestamp = group.timestamps.at(0);
   startTimestamp = group.HasStart() ? firstTimestamp : 0;
   sampleNumbers.assign(group.sampleNumbers.begin(), group.sampleNumbers.end());
   timestamps.assign(group.timestamps.begin(), group.timestamps.end());
   adc.assign(group.adc.at(ch).begin(), group.adc.at(ch).end());
}
