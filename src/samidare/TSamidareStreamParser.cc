#include "TSamidareStreamParser.h"

#include <algorithm>

namespace art {
namespace samidare {

TSamidareStreamParser::TSamidareStreamParser(std::size_t blockSize)
   : fBlockSize(blockSize)
{
}

void TSamidareStreamParser::Reset()
{
   fBuffer.clear();
   fEndOfInput = false;
   fDroppedBytes = 0;
   fCorruptCandidates = 0;
}

void TSamidareStreamParser::Feed(const std::uint8_t *data, std::size_t size)
{
   if (data == nullptr || size == 0)
      return;
   fBuffer.insert(fBuffer.end(), data, data + size);
}

void TSamidareStreamParser::Feed(const std::vector<std::uint8_t> &data)
{
   Feed(data.data(), data.size());
}

std::size_t TSamidareStreamParser::FindHeader(std::size_t begin) const
{
   if (fBuffer.size() < 2 || begin >= fBuffer.size())
      return fBuffer.size();

   for (std::size_t i = begin; i + 1 < fBuffer.size(); ++i) {
      if (fBuffer[i] == 0xaf && fBuffer[i + 1] == 0xaf)
         return i;
   }
   return fBuffer.size();
}

bool TSamidareStreamParser::HasMatchingFooterAtFixedPosition() const
{
   if (fBuffer.size() < fBlockSize || fBlockSize < 4)
      return false;

   const std::size_t footer = fBlockSize - 4;
   return fBuffer[footer] == 0xfa &&
          fBuffer[footer + 1] == 0xfa &&
          fBuffer[footer + 2] == fBuffer[2] &&
          fBuffer[footer + 3] == fBuffer[3];
}

void TSamidareStreamParser::DropPrefix(std::size_t n)
{
   n = std::min(n, fBuffer.size());
   fDroppedBytes += n;
   fBuffer.erase(fBuffer.begin(), fBuffer.begin() + n);
}

TSamidareStreamParser::EPopResult
TSamidareStreamParser::Pop(std::vector<std::uint8_t> &frame)
{
   frame.clear();

   while (true) {
      if (fBuffer.size() < 2) {
         if (fEndOfInput) {
            DropPrefix(fBuffer.size());
            return EPopResult::kEndOfInput;
         }
         return EPopResult::kNeedMoreData;
      }

      const std::size_t header = FindHeader(0);
      if (header == fBuffer.size()) {
         if (!fEndOfInput && !fBuffer.empty() && fBuffer.back() == 0xaf) {
            if (fBuffer.size() > 1)
               DropPrefix(fBuffer.size() - 1);
            return EPopResult::kNeedMoreData;
         }

         DropPrefix(fBuffer.size());
         return fEndOfInput ? EPopResult::kEndOfInput
                            : EPopResult::kNeedMoreData;
      }

      if (header > 0) {
         DropPrefix(header);
         continue;
      }

      if (fBuffer.size() < fBlockSize) {
         if (fEndOfInput) {
            ++fCorruptCandidates;
            DropPrefix(fBuffer.size());
            return EPopResult::kEndOfInput;
         }
         return EPopResult::kNeedMoreData;
      }

      if (HasMatchingFooterAtFixedPosition()) {
         frame.assign(fBuffer.begin(), fBuffer.begin() + fBlockSize);
         fBuffer.erase(fBuffer.begin(), fBuffer.begin() + fBlockSize);
         return EPopResult::kFrame;
      }

      ++fCorruptCandidates;
      const std::size_t nextHeader = FindHeader(2);
      if (nextHeader != fBuffer.size()) {
         DropPrefix(nextHeader);
         continue;
      }

      if (!fEndOfInput) {
         // An invalid frame with no following header cannot become valid by
         // appending bytes. Keep only a possible split header, bounding memory
         // even for arbitrarily long corrupt input.
         DropPrefix(fBuffer.size() - (fBuffer.back() == 0xaf ? 1 : 0));
         return EPopResult::kNeedMoreData;
      }

      DropPrefix(fBuffer.size());
      return EPopResult::kEndOfInput;
   }
}

} // namespace samidare
} // namespace art
