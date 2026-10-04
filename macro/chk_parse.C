#include "TSamidareDecoderV1.h"
#include "TSamidareStreamParser.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <vector>

int chk_parse(const char *filename, int maxBlock=-1)
{
   std::ifstream fin(filename, std::ios::binary);

   if (!fin) {
      std::cerr << "cannot open: " << filename << "\n";
      return 1;
   }

   art::samidare::TSamidareStreamParser parser(60);
   art::samidare::TSamidareDecoderV1 decoder;

   std::vector<std::uint8_t> readbuf(4096);
   std::vector<std::uint8_t> frame;

   std::uint64_t nBlock = 0;

   if (maxBlock == 0) return 0;

   while (true) {
      auto result = parser.Pop(frame);

      if (result ==
          art::samidare::TSamidareStreamParser::EPopResult::kFrame) {

         art::samidare::TSamidareBlock block;

         const auto status =
            decoder.Decode(frame.data(), frame.size(), block);

         if (status != art::samidare::EDecodeStatus::kOk) {
            std::cout
               << "decode error: "
               << art::samidare::DecodeStatusName(status)
               << "\n";
            continue;
         }

         std::cout
            << "block=" << nBlock++
            << " c=" << static_cast<int>(block.chip)
            << " s=" << static_cast<int>(block.sample)
            << " t="
            << std::dec << block.timestamp
            << std::dec
            << ", ";

         for (std::size_t ch = 0;
              ch < block.adc.size();
              ++ch) {
            std::cout
//               << "  ch "
//               << std::setw(2) << ch
//               << " : "
               << block.adc[ch]
               << " ";
         }
        
	 std::cout << "\n";

	 if(maxBlock > 0 && nBlock >= static_cast<std::uint64_t>(maxBlock)) break;

         continue;
      }

      if (result ==
          art::samidare::TSamidareStreamParser::EPopResult::kEndOfInput) {
         break;
      }

      fin.read(
         reinterpret_cast<char *>(readbuf.data()),
         readbuf.size());

      const auto nRead = fin.gcount();

      if (fin.bad() || (fin.fail() && !fin.eof())) return 2;

      if (nRead > 0) {
         parser.Feed(
            readbuf.data(),
            static_cast<std::size_t>(nRead));
      }

      if (fin.eof()) {
         parser.SetEndOfInput(true);
      }
   }

   std::cout
      << "blocks=" << nBlock
      << " corrupt="
      << parser.CorruptCandidates()
      << " dropped="
      << parser.DroppedBytes()
      << "\n";

   return 0;
}
