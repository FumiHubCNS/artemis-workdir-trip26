#include "TSamidareMultiFileReader.h"
#include "TSamidareStreamingEventBuilder.h"
#include "TSamidareResetEpochs.h"
#include "fixtures.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <limits>

using namespace art::samidare;
template<class F> void Throws(F f) {
   bool threw = false;
   try { f(); } catch (const std::exception &) { threw = true; }
   assert(threw);
}
TWaveformGroup Wave(std::uint16_t board, std::uint64_t time, unsigned chip = 0) {
   TWaveformGroup wave;
   wave.key = {board, static_cast<std::uint8_t>(chip)};
   wave.timestamps = {time};
   return wave;
}
TSamidareBlock Start(std::uint16_t board, std::uint64_t time, unsigned chip = 0) {
   TSamidareBlock block;
   block.boardId = board; block.timestamp = time; block.chip = chip;
   return block;
}
int main()
{
   // Prescan limits apply independently to every file, including partial frames.
   // Reopening without a limit preserves every block from the beginning.
   Capture monotonic("bounded-monotonic"), reset("bounded-reset");
   for (auto time : {100u, 200u, 300u, 400u}) monotonic.Add(0, 0, time);
   for (auto time : {100u, 200u, 10u, 20u}) reset.Add(0, 0, time);
   monotonic.Close(); reset.Close();
   for (auto chunk : {17u, 4096u}) {
      for (auto workers : {1u, 2u}) {
         for (auto limit : {120u, 150u, 180u, 1000u}) {
            TSamidareResetEpochs epochs;
            TSamidareMultiFileReader scan({monotonic.path, reset.path}, {10, 11}, chunk, workers, 0, limit);
            std::array<unsigned, 2> counts{};
            while (true) {
               const auto batches = scan.NextBatch();
               if (batches.empty()) break;
               for (const auto &batch : batches)
                  for (const auto &item : batch.blocks) {
                     ++counts[batch.fileIndex];
                     epochs.Scan(item);
                  }
            }
            const auto expected = std::min(limit / 60, 4u);
            assert(counts[0] == expected && counts[1] == expected);
            assert(!epochs.HasReset({10, 0}));
            assert(epochs.HasReset({11, 0}) == (limit >= 180));
            epochs.Rewind();
            TSamidareMultiFileReader reader({monotonic.path, reset.path}, {10, 11}, chunk, workers);
            counts = {};
            while (true) {
               const auto batches = reader.NextBatch();
               if (batches.empty()) break;
               for (const auto &batch : batches)
                  for (const auto &item : batch.blocks) {
                     const auto index = counts[batch.fileIndex]++;
                     if (batch.fileIndex == 0) {
                        assert(item.timestamp == 100 * (index + 1));
                        assert(epochs.Epoch(item) == 1);
                     } else if (limit < 180 && index == 2) {
                        Throws([&] { epochs.Epoch(item); });
                     } else {
                        assert(epochs.Epoch(item) == (limit >= 180 && index < 2 ? 0u : 1u));
                     }
                  }
            }
            assert(counts[0] == 4 && counts[1] == 4);
         }
      }
   }

   // Known field boundaries: high timestamp bits and all 32 ADC channels.
   TSamidareDecoderV1 decoder;
   auto frame = Frame(3, 255, (1ULL << 48) - 1);
   TSamidareBlock block;
   assert(decoder.Decode(frame.data(), frame.size(), block) == EDecodeStatus::kOk);
   assert(block.timestamp == (1ULL << 48) - 1 && block.chip == 3 && block.sample == 255);
   for (unsigned ch = 0; ch < 32; ++ch) assert(block.adc[ch] == TestADC(3, 255, ch));

   // Split headers and long corrupt regions never accumulate without bound.
   TSamidareStreamParser parser;
   std::vector<std::uint8_t> out;
   auto bad = frame;
   bad[56] = 0;
   parser.Feed(bad.data(), bad.size());
   assert(parser.Pop(out) == TSamidareStreamParser::EPopResult::kNeedMoreData);
   assert(parser.BufferedBytes() <= 1);
   std::vector<std::uint8_t> junk(1024, 0x11);
   for (int i = 0; i < 100; ++i) {
      parser.Feed(junk);
      parser.Pop(out);
      assert(parser.BufferedBytes() <= 1);
   }
   for (auto byte : frame) { parser.Feed(&byte, 1); parser.Pop(out); }
   assert(out == std::vector<std::uint8_t>(frame.begin(), frame.end()));
   parser.Feed(frame.data(), 17);
   parser.SetEndOfInput();
   assert(parser.Pop(out) == TSamidareStreamParser::EPopResult::kEndOfInput);

   // Variable lengths, sample gaps, nonzero wrap boundary, and independent boards.
   TSamidareWaveformBuilder waves;
   waves.Push(Start(0, 100));
   block = Start(0, 132); block.sample = 2; waves.Push(block);
   block = Start(0, 200); block.sample = 1; waves.Push(block);
   TWaveformGroup wave;
   assert(waves.Pop(wave) && wave.timestamps.size() == 2);
   assert(wave.quality & kSampleDiscontinuity);
   waves.Push(Start(1, 500));
   waves.FlushBoard(0);
   assert(waves.Pop(wave) && (wave.quality & kMissingStart) && (wave.quality & kEndOfInput));
   assert(!waves.Pop(wave));
   waves.FlushBoard(1);
   assert(waves.Pop(wave) && wave.key.boardId == 1);

   TSamidareStreamingEventBuilder builder;
   TWaveformEvent event;
   builder.Reset(10, 20, 1, 20, {0, 1, 2});
   builder.Observe(Start(0, 100)); builder.Push(Wave(0, 100));
   builder.Observe(Start(1, 90)); builder.Push(Wave(1, 90));
   builder.Observe(Start(2, 120)); builder.Push(Wave(2, 120));
   assert(!builder.Pop(event));
   builder.Observe(Start(0, 121)); builder.Observe(Start(1, 121));
   assert(!builder.Pop(event)); // Third board can still have a boundary waveform.
   builder.FinishBoard(2);
   assert(builder.Pop(event) && event.timestamp == 100 && event.complete && event.waveforms.size() == 3);
   assert(!event.ambiguous && !builder.Pop(event));
   Throws([&] { builder.Observe(Start(0, 119)); });

   builder.Reset(10, 20, 1, 20, {0, 1});
   builder.Push(Wave(0, 100)); builder.Push(Wave(1, 89)); builder.Push(Wave(1, 121));
   builder.Finish();
   assert(builder.Pop(event) && event.waveforms.size() == 1 && !event.complete);
   assert(builder.Pop(event) && event.timestamp == 89 && event.waveforms.size() == 1);
   assert(builder.Pop(event) && event.timestamp == 121 && event.waveforms.size() == 1);

   builder.Reset(10, 10, 1, 2, {0});
   builder.Push(Wave(0, 100)); builder.Push(Wave(0, 101));
   Throws([&] { builder.Push(Wave(0, 102)); });
   builder.Finish();
   assert(builder.Pop(event) && event.ambiguous && event.waveforms.size() == 2);
   builder.Reset(10, 10, 1, 4, {0, 1});
   builder.Push(Wave(0, 0)); builder.Push(Wave(1, 1)); builder.Finish();
   assert(builder.Pop(event) && event.complete);
   const auto max = std::numeric_limits<std::uint64_t>::max();
   builder.Reset(10, 10, 1, 4, {0, 1});
   builder.Push(Wave(0, max)); builder.Push(Wave(1, max - 10)); builder.Finish();
   assert(builder.Pop(event) && event.complete);

   // A sparse first board must not retain all earlier dense-board waveforms.
   builder.Reset(1, 1, 1, 4, {0, 1}, true);
   builder.Observe(Start(0, 10000)); builder.Push(Wave(0, 10000));
   builder.Observe(Start(0, 20000));
   for (unsigned time = 10; time < 1000; time += 10) {
      builder.Push(Wave(1, time)); builder.Observe(Start(1, time + 10));
      assert(builder.Pop(event) && event.timestamp == time && event.waveforms.size() == 1);
      assert(!builder.Pop(event));
   }
   builder.Finish();
   assert(builder.Pop(event) && event.timestamp == 10000);
   assert(!builder.Pop(event));

   // Chunk-level round robin is identical for one or several workers, even
   // when a file ends early and when a frame spans many chunks.
   Capture a("round-a"), b("round-b"), c("round-c");
   for (unsigned i = 0; i < 7; ++i) a.Add(0, i, 1000 + i);
   for (unsigned i = 0; i < 2; ++i) b.Add(0, i, 2000 + i);
   for (unsigned i = 0; i < 5; ++i) c.Add(0, i, 3000 + i);
   a.Close(); b.Close(); c.Close();
   for (auto chunk : {1u, 60u, 77u}) {
      std::vector<std::pair<std::size_t, std::uint64_t>> reference;
      for (auto workers : {1u, 2u, 3u}) {
         TSamidareMultiFileReader reader({a.path, b.path, c.path}, {10, 11, 12}, chunk, workers);
         std::vector<std::pair<std::size_t, std::uint64_t>> actual;
         std::array<unsigned, 3> rounds{}, done{};
         while (true) {
            auto batches = reader.NextBatch();
            if (batches.empty()) break;
            for (const auto &batch : batches) {
               const auto i = batch.fileIndex;
               ++rounds[i];
               for (unsigned j = 0; j < 3; ++j) if (!done[j]) assert(rounds[i] <= rounds[j] + 1);
               if (batch.finished) ++done[i];
               for (const auto &decoded : batch.blocks) {
                  assert(decoded.boardId == 10 + i);
                  actual.emplace_back(i, decoded.timestamp);
               }
            }
         }
         assert((done == std::array<unsigned, 3>{1, 1, 1}));
         assert(actual.size() == 14);
         if (workers == 1) reference = actual;
         else assert(actual == reference);
      }
   }
}
