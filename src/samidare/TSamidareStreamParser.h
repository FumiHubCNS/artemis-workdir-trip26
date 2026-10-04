#ifndef ART_SAMIDARE_TSAMIDARESTREAMPARSER_H
#define ART_SAMIDARE_TSAMIDARESTREAMPARSER_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace art {
namespace samidare {

class TSamidareStreamParser {
public:
   enum class EPopResult {
      kFrame,
      kNeedMoreData,
      kEndOfInput
   };

   explicit TSamidareStreamParser(std::size_t blockSize = 60);

   void Reset();

   void Feed(const std::uint8_t *data, std::size_t size);
   void Feed(const std::vector<std::uint8_t> &data);

   void SetEndOfInput(bool value = true) { fEndOfInput = value; }

   EPopResult Pop(std::vector<std::uint8_t> &frame);

   std::size_t BufferedBytes() const { return fBuffer.size(); }
   std::uint64_t DroppedBytes() const { return fDroppedBytes; }
   std::uint64_t CorruptCandidates() const { return fCorruptCandidates; }

private:
   std::size_t FindHeader(std::size_t begin) const;
   bool HasMatchingFooterAtFixedPosition() const;
   void DropPrefix(std::size_t n);

private:
   std::size_t fBlockSize;
   std::vector<std::uint8_t> fBuffer;
   bool fEndOfInput = false;
   std::uint64_t fDroppedBytes = 0;
   std::uint64_t fCorruptCandidates = 0;
};

} // namespace samidare
} // namespace art

#endif
