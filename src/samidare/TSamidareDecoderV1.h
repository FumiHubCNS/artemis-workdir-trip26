#ifndef ART_SAMIDARE_TSAMIDAREDECODERV1_H
#define ART_SAMIDARE_TSAMIDAREDECODERV1_H

#include "ISamidareDecoder.h"

namespace art {
namespace samidare {

class TSamidareDecoderV1 : public ISamidareDecoder {
public:
   static constexpr std::size_t kBlockSize = kBlockBytes;

   std::size_t BlockSize() const override { return kBlockSize; }

   EDecodeStatus Decode(const std::uint8_t *data,
                        std::size_t size,
                        TSamidareBlock &out) const override;

private:
   static std::uint16_t ReadBE16(const std::uint8_t *p);
   static std::uint16_t Read10BitMSB(const std::uint8_t *payload,
                                     std::size_t bitOffset);
};

} // namespace samidare
} // namespace art

#endif
