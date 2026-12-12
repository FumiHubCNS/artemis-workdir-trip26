#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

// Read only the tail; no ADC decoding, waveform building, or ARTEMIS loop.
// blockBytes=60 matches TSamidareDecoderV1. Use 340 for that frame length
// only if it has the same timestamp header and matching four-byte footer.
// Returns the maximum raw timestamp in the inspected window (DAQ ticks).
unsigned long long max_timestamp(const char *file = "", int tailSamples = 16,
                                 int blockBytes = 60)
{
   if (!file || !*file || tailSamples <= 0 || blockBytes < 20)
      throw std::invalid_argument("max_timestamp(file, tailSamples>0, blockBytes>=20)");

   std::ifstream input(file, std::ios::binary | std::ios::ate);
   if (!input) throw std::runtime_error(std::string("Cannot open: ") + file);
   const std::streamoff end = input.tellg();
   if (end < 0) throw std::runtime_error("Cannot determine file size");
   // One extra frame covers a partial frame at EOF or at the read boundary.
   const std::uint64_t requested = (std::uint64_t(tailSamples) + 1) * blockBytes;
   const auto count = std::min<std::uint64_t>(end, requested);
   if (count > std::numeric_limits<std::size_t>::max() ||
       count > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()))
      throw std::invalid_argument("Tail window too large");
   const auto start = end - static_cast<std::streamoff>(count);
   std::vector<unsigned char> bytes(static_cast<std::size_t>(count));
   input.seekg(start);
   if (!input) throw std::runtime_error("Cannot seek to file tail");
   if (count) input.read(reinterpret_cast<char *>(bytes.data()), count);
   if (count && (!input || static_cast<std::uint64_t>(input.gcount()) != count))
      throw std::runtime_error("Cannot read file tail (file may have been truncated)");

   unsigned long long maximum = 0;
   std::streamoff maximumOffset = 0;
   unsigned int maximumChip = 0, maximumSample = 0;
   std::size_t valid = 0;
   const auto length = static_cast<std::size_t>(blockBytes);
   for (std::size_t i = 0; i + length <= bytes.size();) {
      const auto *p = bytes.data() + i;
      if (p[0] != 0xaf || p[1] != 0xaf || p[4] != 0xaf || p[5] != 0xfa ||
          p[8] != 0xfa || p[9] != 0xaf || p[12] != 0xff || p[13] != 0xfa ||
          p[length - 4] != 0xfa || p[length - 3] != 0xfa ||
          p[length - 2] != p[2] || p[length - 1] != p[3]) {
         ++i;
         continue;
      }
      unsigned long long timestamp = 0;
      for (const int offset : {6, 7, 10, 11, 14, 15})
         timestamp = (timestamp << 8) | p[offset];
      if (!valid || timestamp > maximum) {
         maximum = timestamp;
         maximumOffset = start + static_cast<std::streamoff>(i);
         maximumChip = p[2];
         maximumSample = p[3];
      }
      ++valid;
      i += length;
   }
   if (!valid)
      throw std::runtime_error("No valid blocks in tail; check blockBytes or increase tailSamples");
   std::cout << file << ": max_timestamp=" << maximum << " ticks"
             << " chip=" << maximumChip << " sample=" << maximumSample
             << " offset=" << maximumOffset << " valid_blocks=" << valid
             << " bytes_read=" << count << '\n';
   return maximum;
}
