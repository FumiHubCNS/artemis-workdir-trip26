#ifndef ART_SAMIDARE_TSAMIDAREBLOCK_H
#define ART_SAMIDARE_TSAMIDAREBLOCK_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace art {
namespace samidare {

static constexpr std::size_t kNumChannels = 32;
static constexpr std::size_t kPayloadBytes = 40;
static constexpr std::size_t kBlockBytes = 60;

struct TSamidareBlock {
   std::uint16_t boardId = 0;
   std::uint8_t chip = 0;
   std::uint8_t sample = 0;
   std::uint64_t timestamp = 0;
   std::array<std::uint16_t, kNumChannels> adc{};

   void Clear()
   {
      boardId = 0;
      chip = 0;
      sample = 0;
      timestamp = 0;
      adc.fill(0);
   }
};

enum class EDecodeStatus {
   kOk,
   kNeedMoreData,
   kWrongSize,
   kBadHeader,
   kBadFooter,
   kChipMismatch,
   kSampleMismatch,
};

inline const char *DecodeStatusName(EDecodeStatus status)
{
   switch (status) {
   case EDecodeStatus::kOk: return "ok";
   case EDecodeStatus::kNeedMoreData: return "need-more-data";
   case EDecodeStatus::kWrongSize: return "wrong-size";
   case EDecodeStatus::kBadHeader: return "bad-header";
   case EDecodeStatus::kBadFooter: return "bad-footer";
   case EDecodeStatus::kChipMismatch: return "chip-mismatch";
   case EDecodeStatus::kSampleMismatch: return "sample-mismatch";
   }
   return "unknown";
}

} // namespace samidare
} // namespace art

#endif
