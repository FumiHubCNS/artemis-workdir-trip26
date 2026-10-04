#include "TSamidareDecoderV1.h"
#include "TSamidareStreamParser.h"
#include "TSamidareWaveform.h"
#include "TClonesArray.h"
#include "TFile.h"
#include "TTree.h"
#include <fstream>
#include <iostream>

// One tree entry contains the 32 channel waveforms of one chip acquisition.
// CREATE deliberately refuses to overwrite any existing file.
int chk_waveforms(const char *input, const char *output = "waveforms.root",
                  unsigned board = 0xdc0a, int printGroups = 8, int chunkBytes = 65536)
{
   using namespace art::samidare;
   if (board > 0xffff || chunkBytes <= 0) return 1;
   std::ifstream in(input, std::ios::binary);
   if (!in) { std::cerr << "cannot open " << input << '\n'; return 1; }
   TFile out(output, "RECREATE");
   if (out.IsZombie()) return 1;
   TTree tree("tree", "Reconstructed chip acquisitions (not physics events)");
   TClonesArray storage("art::TSamidareWaveform", 32);
   auto *channels = &storage;
   tree.Branch("w", &channels);
   TSamidareDecoderV1 decoder;
   TSamidareStreamParser parser;
   TSamidareWaveformBuilder builder;
   std::vector<std::uint8_t> buffer(chunkBytes), frame;
   std::uint64_t decoded = 0, rejected = 0, groups = 0, flagged = 0;
   auto drain = [&]() {
      TWaveformGroup group;
      while (builder.Pop(group)) {
         storage.Clear("C");
         for (std::size_t ch = 0; ch < kNumChannels; ++ch)
            static_cast<art::TSamidareWaveform *>(storage.ConstructedAt(ch))->Assign(group, ch);
         if (printGroups < 0 || groups < static_cast<unsigned>(printGroups))
            std::cout << "group=" << groups << " board=" << group.key.boardId
                      << " chip=" << unsigned(group.key.chip)
                      << " samples=" << group.timestamps.size()
                      << " first=" << group.timestamps.front()
                      << " last=" << group.timestamps.back()
                      << " quality=0x" << std::hex << group.quality << std::dec << '\n';
         ++groups;
         if (group.quality) ++flagged;
         if (tree.Fill() < 0) throw std::runtime_error("waveform tree write failed");
      }
   };
   while (true) {
      const auto result = parser.Pop(frame);
      if (result == TSamidareStreamParser::EPopResult::kEndOfInput) break;
      if (result == TSamidareStreamParser::EPopResult::kFrame) {
         TSamidareBlock block;
         if (decoder.Decode(frame.data(), frame.size(), block) != EDecodeStatus::kOk) {
            ++rejected; continue;
         }
         block.boardId = board;
         ++decoded;
         builder.Push(block);
         drain();
      } else {
         in.read(reinterpret_cast<char *>(buffer.data()), buffer.size());
         parser.Feed(buffer.data(), static_cast<std::size_t>(in.gcount()));
         if (in.bad() || (in.fail() && !in.eof())) {
            std::cerr << "read error: " << input << '\n'; return 2;
         }
         if (in.eof()) parser.SetEndOfInput();
      }
   }
   builder.Flush();
   drain();
   if (tree.Write() <= 0) return 2;
   std::cout << "decoded=" << decoded << " rejected=" << rejected << " groups=" << groups
             << " flagged=" << flagged << " corrupt=" << parser.CorruptCandidates()
             << " dropped=" << parser.DroppedBytes() << '\n';
   return 0;
}
