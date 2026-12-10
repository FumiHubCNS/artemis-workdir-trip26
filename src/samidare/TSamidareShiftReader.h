#ifndef ART_TSAMIDARESHIFTREADER_H
#define ART_TSAMIDARESHIFTREADER_H

#include "TSamidareMap.h"
#include "TSamidareStreamParser.h"
#include "TSamidareDecoderV1.h"
#include <algorithm>
#include <memory>
#include <sys/stat.h>

namespace art::samidare {
// Temporary file transport for shift monitoring. No ROOT or offline-store state.
struct ShiftRun {
   std::map<std::uint64_t, std::string> files;
   std::filesystem::file_time_type modified{};
   std::string signature;
};
inline std::map<std::string, ShiftRun> ScanShiftRuns(const std::string &directory)
{
   std::map<std::string, ShiftRun> runs;
   for (const auto &entry : std::filesystem::directory_iterator(directory)) {
      if (!entry.is_regular_file() || entry.path().extension() != ".bin") continue;
      const auto stem = entry.path().stem().string();
      const auto split = stem.rfind('_');
      if (split == std::string::npos || split == 0) continue;
      std::uint64_t board;
      try { board = ParseBoardID(stem.substr(split + 1)); }
      catch (const std::invalid_argument &) { continue; }
      auto &run = runs[stem.substr(0, split)];
      if (!run.files.emplace(board, entry.path().string()).second)
         throw std::runtime_error("Duplicate board in run: " + stem);
      const auto modified = entry.last_write_time();
      if (run.files.size() == 1 || modified > run.modified) run.modified = modified;
   }
   for (auto &run : runs)
      for (const auto &file : run.second.files) {
         struct stat st{};
         if (::stat(file.second.c_str(), &st)) throw std::runtime_error("Cannot stat " + file.second);
         run.second.signature += file.second + ":" + std::to_string(st.st_ino) + ":" +
            std::to_string(st.st_size) + ":" + std::to_string(st.st_mtim.tv_sec) + ":" +
            std::to_string(st.st_mtim.tv_nsec) + "\n";
      }
   return runs;
}

class TSamidareShiftReader {
public:
   struct Batch {
      std::vector<TSamidareBlock> blocks;
      std::uint64_t bytes = 0, dropped = 0, rejected = 0;
      bool finished = false;
      std::uint16_t board = 0;
   };
   explicit TSamidareShiftReader(std::size_t chunkBytes) : fChunkBytes(chunkBytes)
   { if (!chunkBytes) throw std::invalid_argument("ReadChunkBytes must be positive"); }

   void Add(const std::string &path, std::uint16_t board)
   {
      for (const auto &input : fInputs) {
         if (input->board != board) continue;
         if (input->path != path) throw std::runtime_error("Board file replaced: " + path);
         return;
      }
      if (fClosing) throw std::runtime_error("File appeared while finalizing run: " + path);
      auto input = std::make_unique<Input>();
      input->path = path; input->board = board;
      const auto st = Stat(path);
      input->device = st.st_dev; input->inode = st.st_ino;
      input->size = st.st_size;
      input->stream.open(path, std::ios::binary);
      if (!input->stream) throw std::runtime_error("Cannot open " + path);
      fInputs.push_back(std::move(input));
   }
   void Finish()
   {
      if (fClosing) return;
      for (auto &input : fInputs) input->limit = Check(*input).st_size;
      fClosing = true;
   }
   bool Done() const
   {
      return fClosing && std::all_of(fInputs.begin(), fInputs.end(),
                                    [](const auto &p) { return p->finished; });
   }
   Batch Next(const std::vector<std::uint16_t> &waiting = {})
   {
      // Do not read ahead on fast boards when a slow/late board holds the watermark.
      // Keep backpressure during final drain; absent boards must not block it.
      const bool hasWaitingInput = std::any_of(fInputs.begin(), fInputs.end(), [&](const auto &input) {
         return !input->finished && std::find(waiting.begin(), waiting.end(), input->board) != waiting.end();
      });
      for (std::size_t n = 0; n < fInputs.size(); ++n) {
         auto &input = *fInputs[fCursor++ % fInputs.size()];
         if (input.finished) continue;
         if (!waiting.empty() && (!fClosing || hasWaitingInput) &&
             std::find(waiting.begin(), waiting.end(), input.board) == waiting.end()) continue;
         const auto st = Check(input);
         const auto end = fClosing ? input.limit : static_cast<std::uint64_t>(st.st_size);
         const auto count = std::min<std::uint64_t>(fChunkBytes, end - input.offset);
         if (!count && !fClosing) continue;
         Batch batch; batch.board = input.board;
         std::vector<std::uint8_t> bytes(count);
         input.stream.clear(); // Temporary EOF is not end of input.
         if (count) input.stream.read(reinterpret_cast<char *>(bytes.data()), count);
         const auto got = count ? static_cast<std::uint64_t>(input.stream.gcount()) : 0;
         if (input.stream.bad() || got != count) throw std::runtime_error("Short read: " + input.path);
         input.offset += got; batch.bytes = got;
         input.parser.Feed(bytes.data(), got);
         if (fClosing && input.offset == input.limit) input.parser.SetEndOfInput();
         const auto dropped = input.parser.DroppedBytes();
         std::vector<std::uint8_t> frame;
         TSamidareDecoderV1 decoder;
         while (true) {
            const auto status = input.parser.Pop(frame);
            if (status == TSamidareStreamParser::EPopResult::kNeedMoreData) break;
            if (status == TSamidareStreamParser::EPopResult::kEndOfInput) {
               batch.finished = input.finished = true;
               break;
            }
            TSamidareBlock block;
            if (decoder.Decode(frame.data(), frame.size(), block) != EDecodeStatus::kOk) {
               ++batch.rejected; continue;
            }
            block.boardId = input.board;
            batch.blocks.push_back(std::move(block));
         }
         batch.dropped = input.parser.DroppedBytes() - dropped;
         return batch;
      }
      return {};
   }
private:
   struct Input {
      std::string path;
      std::uint16_t board = 0;
      std::ifstream stream;
      TSamidareStreamParser parser;
      dev_t device{}; ino_t inode{};
      std::uint64_t offset = 0, size = 0, limit = 0;
      bool finished = false;
   };
   static struct stat Stat(const std::string &path)
   {
      struct stat st{};
      if (::stat(path.c_str(), &st) || !S_ISREG(st.st_mode)) throw std::runtime_error("Cannot stat regular file " + path);
      return st;
   }
   static struct stat Check(Input &input)
   {
      const auto st = Stat(input.path);
      if (st.st_dev != input.device || st.st_ino != input.inode ||
          static_cast<std::uint64_t>(st.st_size) < input.size)
         throw std::runtime_error("Input replaced or truncated: " + input.path);
      input.size = st.st_size;
      return st;
   }
   std::vector<std::unique_ptr<Input>> fInputs;
   std::size_t fChunkBytes, fCursor = 0;
   bool fClosing = false;
};
}
#endif
