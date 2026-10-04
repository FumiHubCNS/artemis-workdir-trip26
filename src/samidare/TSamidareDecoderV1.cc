#include "TSamidareDecoderV1.h"

namespace art {
namespace samidare {

std::uint16_t TSamidareDecoderV1::ReadBE16(const std::uint8_t *p)
{
   return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(p[0]) << 8) |
      static_cast<std::uint16_t>(p[1]));
}

std::uint16_t
TSamidareDecoderV1::Read10BitMSB(const std::uint8_t *payload,
                                 std::size_t bitOffset)
{
   std::uint16_t value = 0;

   for (std::size_t i = 0; i < 10; ++i) {
      const std::size_t pos = bitOffset + i;
      const std::size_t byteIndex = pos / 8;
      const std::size_t bitIndex = 7 - (pos % 8);

      value <<= 1;
      value |= static_cast<std::uint16_t>(
         (payload[byteIndex] >> bitIndex) & 0x1u);
   }

   return value;
}

EDecodeStatus
TSamidareDecoderV1::Decode(const std::uint8_t *data,
                           std::size_t size,
                           TSamidareBlock &out) const
{
   out.Clear();

   if (data == nullptr)
      return EDecodeStatus::kWrongSize;

   if (size < kBlockSize)
      return EDecodeStatus::kNeedMoreData;

   if (size != kBlockSize)
      return EDecodeStatus::kWrongSize;

   const bool headerOk =
      data[0] == 0xaf && data[1] == 0xaf &&
      data[4] == 0xaf && data[5] == 0xfa &&
      data[8] == 0xfa && data[9] == 0xaf &&
      data[12] == 0xff && data[13] == 0xfa;

   if (!headerOk)
      return EDecodeStatus::kBadHeader;

   if (data[56] != 0xfa || data[57] != 0xfa)
      return EDecodeStatus::kBadFooter;

   if (data[2] != data[58])
      return EDecodeStatus::kChipMismatch;

   if (data[3] != data[59])
      return EDecodeStatus::kSampleMismatch;

   out.chip = data[2];
   out.sample = data[3];

   const std::uint64_t tHi = ReadBE16(data + 6);
   const std::uint64_t tMid = ReadBE16(data + 10);
   const std::uint64_t tLo = ReadBE16(data + 14);

   out.timestamp = (tHi << 32) | (tMid << 16) | tLo;

   const std::uint8_t *payload = data + 16;
   for (std::size_t ch = 0; ch < kNumChannels; ++ch)
      out.adc[ch] = Read10BitMSB(payload, ch * 10);

   return EDecodeStatus::kOk;
}

} // namespace samidare
} // namespace at
