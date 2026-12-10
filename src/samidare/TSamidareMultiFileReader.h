#ifndef ART_SAMIDARE_MULTIFILEREADER_H
#define ART_SAMIDARE_MULTIFILEREADER_H

#include "TSamidareDecoderV1.h"
#include "TSamidareStreamParser.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace art { namespace samidare {

// Workers touch only their own input and plain C++ data, never ROOT objects.
// Every live file gets one chunk per round, independent of worker count.
class TSamidareMultiFileReader {
public:
   struct Batch {
      std::size_t fileIndex = 0;
      std::vector<TSamidareBlock> blocks;
      bool finished = false;
      std::uint64_t rejected = 0;
      std::uint64_t droppedBytes = 0;
   };

   TSamidareMultiFileReader(const std::vector<std::string> &paths,
                            const std::vector<std::uint16_t> &boards,
                            std::size_t chunkBytes, std::size_t workers,
                            unsigned roundPauseMs = 0, std::size_t maxBytesPerFile = 0)
      : fChunkBytes(chunkBytes), fWorkers(workers), fRoundPauseMs(roundPauseMs),
        fMaxBytesPerFile(maxBytesPerFile)
   {
      if (paths.empty() || paths.size() != boards.size() || !chunkBytes || !workers)
         throw std::invalid_argument("Invalid multi-file reader configuration");
      for (std::size_t i = 0; i < paths.size(); ++i) {
         auto input = std::make_unique<Input>();
         input->path = paths[i];
         input->board = boards[i];
         input->stream.open(paths[i], std::ios::binary);
         if (!input->stream) throw std::runtime_error("Cannot open input file " + paths[i]);
         fInputs.push_back(std::move(input));
      }
   }

   std::vector<Batch> NextBatch(const std::vector<std::uint16_t> &priorityBoards = {})
   {
      // A blocked event needs progress from these boards, not more buffered
      // waveforms from sources already beyond its window. Rotate fairly.
      if (!priorityBoards.empty()) {
         for (std::size_t n = 0; n < fInputs.size(); ++n) {
            const auto index = fPriorityCursor++ % fInputs.size();
            const auto &input = fInputs[index];
            if (!input->finished && std::find(priorityBoards.begin(), priorityBoards.end(), input->board) != priorityBoards.end())
               return {ReadChunk(index)};
         }
      }
      if (std::all_of(fInputs.begin(), fInputs.end(),
                     [](const auto &input) { return input->finished; })) return {};
      if (fCursor == fInputs.size()) {
         fCursor = 0;
         if (fRoundPauseMs) std::this_thread::sleep_for(std::chrono::milliseconds(fRoundPauseMs));
      }
      std::vector<std::size_t> indices;
      while (fCursor < fInputs.size() && indices.size() < fWorkers) {
         if (!fInputs[fCursor]->finished) indices.push_back(fCursor);
         ++fCursor;
      }
      if (indices.empty()) return NextBatch();
      std::vector<Batch> result;
      if (indices.size() == 1) {
         result.push_back(ReadChunk(indices.front()));
      } else {
         std::vector<std::future<Batch>> jobs;
         for (auto index : indices)
            jobs.push_back(std::async(std::launch::async, [this, index] { return ReadChunk(index); }));
         // Join in input order: thread scheduling cannot change event anchors.
         for (auto &job : jobs) result.push_back(job.get());
      }
      return result;
   }

private:
   std::size_t fPriorityCursor = 0;
   struct Input {
      std::string path;
      std::uint16_t board = 0;
      std::ifstream stream;
      TSamidareStreamParser parser;
      bool finished = false;
      std::size_t bytesRead = 0;
   };
   Batch ReadChunk(std::size_t index)
   {
      auto &input = *fInputs[index];
      Batch batch;
      batch.fileIndex = index;
      // A bounded prescan treats its byte limit as EOF; normal reads are unlimited.
      const auto size = fMaxBytesPerFile ? std::min(fChunkBytes, fMaxBytesPerFile - input.bytesRead) : fChunkBytes;
      std::vector<std::uint8_t> bytes(size);
      input.stream.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
      if (input.stream.bad() || (input.stream.fail() && !input.stream.eof()))
         throw std::runtime_error("Error reading input file " + input.path);
      input.parser.Feed(bytes.data(), static_cast<std::size_t>(input.stream.gcount()));
      input.bytesRead += static_cast<std::size_t>(input.stream.gcount());
      if (input.stream.eof() || (fMaxBytesPerFile && input.bytesRead == fMaxBytesPerFile))
         input.parser.SetEndOfInput();
      const auto dropped = input.parser.DroppedBytes();
      TSamidareDecoderV1 decoder;
      std::vector<std::uint8_t> frame;
      while (true) {
         const auto status = input.parser.Pop(frame);
         if (status == TSamidareStreamParser::EPopResult::kNeedMoreData) break;
         if (status == TSamidareStreamParser::EPopResult::kEndOfInput) {
            batch.finished = input.finished = true;
            input.stream.close();
            break;
         }
         TSamidareBlock block;
         if (decoder.Decode(frame.data(), frame.size(), block) != EDecodeStatus::kOk) {
            ++batch.rejected;
            continue;
         }
         block.boardId = input.board;
         batch.blocks.push_back(std::move(block));
      }
      batch.droppedBytes = input.parser.DroppedBytes() - dropped;
      return batch;
   }

   std::vector<std::unique_ptr<Input>> fInputs;
   std::size_t fChunkBytes, fWorkers, fCursor = 0;
   unsigned fRoundPauseMs;
   std::size_t fMaxBytesPerFile;
};
} }
#endif
