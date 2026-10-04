#ifndef ART_SAMIDARE_ISAMIDAREDECODER_H
#define ART_SAMIDARE_ISAMIDAREDECODER_H

#include "TSamidareBlock.h"

#include <cstddef>
#include <cstdint>

namespace art {
namespace samidare {

class ISamidareDecoder {
public:
   virtual ~ISamidareDecoder() = default;

   virtual std::size_t BlockSize() const = 0;

   virtual EDecodeStatus Decode(const std::uint8_t *data,
                                std::size_t size,
                                TSamidareBlock &out) const = 0;
};

} // namespace samidare
} // namespace art

#endif
