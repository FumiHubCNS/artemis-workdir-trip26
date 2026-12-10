#include "TSamidareShiftReader.h"
#include "TSamidareShiftEventStore.h"
#include "TSamidareEventStore.h"
#include "TSamidareEventInfo.h"
#include "TSamidareRawDataFadc.h"
#include "TParameterStrings.h"
#include "TConditionBit.h"
#include "fixtures.h"
#include <yaml-cpp/yaml.h>
#include <cassert>
#include <iostream>
#include <unistd.h>

using namespace art::samidare;
namespace fs = std::filesystem;
struct Directory {
   fs::path path;
   Directory() { char pattern[] = "/tmp/samidare-shift-test-XXXXXX"; path = ::mkdtemp(pattern); }
   ~Directory() { fs::remove_all(path); }
};
void Append(const fs::path &path, const std::uint8_t *data, std::size_t size)
{
   std::ofstream out(path, std::ios::binary | std::ios::app);
   out.write(reinterpret_cast<const char *>(data), size);
}
void Wave(const fs::path &path, std::uint64_t timestamp)
{
   for (unsigned i = 0; i < 2; ++i) {
      const auto frame = Frame(0, i, timestamp + 32 * i);
      Append(path, frame.data(), frame.size());
   }
}
void Configure(art::TProcessor &processor, const std::string &yaml, art::TEventCollection &col)
{
   auto *parameters = new art::TParameterStrings;
   YAML::Load(yaml) >> parameters;
   processor.SetParameters(parameters); processor.InitProc(&col);
   if (processor.IsError()) throw std::runtime_error(processor.GetErrorMessage());
}
struct Event {
   std::uint64_t timestamp;
   std::vector<std::vector<std::uint64_t>> samples;
   bool operator==(const Event &other) const { return timestamp == other.timestamp && samples == other.samples; }
};
std::vector<Event> Pump(art::TProcessor &store, art::TEventCollection &col, art::TConditionBit &condition)
{
   auto *info = *reinterpret_cast<art::TSamidareEventInfo **>(col.GetObjectRef("samidareEventInfo"));
   auto *waves = *reinterpret_cast<TClonesArray **>(col.GetObjectRef("waveforms"));
   std::vector<Event> result;
   condition.Unset(art::TLoop::kStopLoop); condition.Unset(art::TLoop::kStopEvent);
   store.PreLoop();
   for (unsigned n = 0; n < 10000; ++n) {
      store.Process();
      if (store.IsError()) throw std::runtime_error(store.GetErrorMessage());
      if (!condition.IsSet(art::TLoop::kStopEvent)) {
         Event event{info->timestamp, {}};
         for (int i = 0; i < waves->GetEntriesFast(); ++i) {
            auto *wave = static_cast<art::TSamidareRawDataFadc *>(waves->At(i));
            std::vector<std::uint64_t> channel{static_cast<std::uint64_t>(wave->GetSegID()),
               static_cast<std::uint64_t>(wave->GetGeo()), static_cast<std::uint64_t>(wave->GetCh()),
               wave->GetTimestamp(), static_cast<std::uint64_t>(wave->GetPattern())};
            for (int j = 0; j < wave->GetNumSample(); ++j) channel.push_back(wave->GetSample()[j]);
            event.samples.push_back(std::move(channel));
         }
         std::sort(event.samples.begin(), event.samples.end());
         result.push_back(std::move(event));
      }
      if (condition.IsSet(art::TLoop::kStopLoop)) return result;
      condition.Unset(art::TLoop::kStopEvent);
   }
   throw std::runtime_error("Processor did not yield");
}
int main()
{
   Directory directory;
   // Every split within a frame survives temporary EOF, without duplicate blocks.
   const auto frame = Frame(0, 0, 100);
   for (unsigned split = 0; split < frame.size(); ++split) {
      auto path = directory.path / ("split" + std::to_string(split) + "_1.bin");
      Append(path, frame.data(), split);
      TSamidareShiftReader reader(17); reader.Add(path.string(), 1);
      unsigned count = 0;
      for (unsigned n = 0; n < 10; ++n) { auto b = reader.Next(); count += b.blocks.size(); assert(!b.finished); }
      assert(count == 0);
      Append(path, frame.data() + split, frame.size() - split);
      for (unsigned n = 0; n < 10; ++n) count += reader.Next().blocks.size();
      assert(count == 1);
      reader.Finish();
      while (!reader.Done()) count += reader.Next().blocks.size();
      assert(count == 1);
      fs::remove(path);
   }
   const auto a = directory.path / "SSD_test_015_1.bin", b = directory.path / "SSD_test_015_2.bin";
   const auto mapping = directory.path / "boards.map", config = directory.path / "mapper.conf";
   { std::ofstream out(mapping); out << "63 0 1 0 0\n63 1 2 0 0\n"; }
   { std::ofstream out(config); out << mapping.string() << " 1\n"; }
   Wave(a, 100); Wave(a, 200);
   const auto runs = ScanShiftRuns(directory.path.string());
   assert(runs.size() == 1 && runs.count("SSD_test_015") && runs.begin()->second.files.size() == 1);
   std::vector<Event> online;
   {
      art::TEventCollection col; art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TSamidareShiftEventStore store;
      Configure(store, "InputDirectory: '" + directory.path.string() + "'\nRunName: SSD_test_015\nMapConfig: '" +
         config.string() + "'\nExpectedChipMask: 1\nReadChunkBytes: 61\nSliceMs: 1000\n", col);
      assert(Pump(store, col, condition).empty()); // Second board hasn't appeared yet.
      assert(Pump(store, col, condition).empty());
      Wave(b, 100); Wave(b, 200);
      online = Pump(store, col, condition);
      assert(online.size() == 1 && online.front().timestamp == 100);
      for (unsigned n = 0; n < 3; ++n) assert(Pump(store, col, condition).empty());
      Wave(a, 300);
      const auto next = Frame(0, 0, 300);
      Append(b, next.data(), 30);
      assert(Pump(store, col, condition).empty());
      Append(b, next.data() + 30, 30);
      const auto tail = Frame(0, 1, 332); Append(b, tail.data(), tail.size());
      auto more = Pump(store, col, condition);
      assert(more.size() == 1 && more.front().timestamp == 200);
      online.insert(online.end(), more.begin(), more.end());
      assert(!condition.IsSet(art::TLoop::kEndOfRun));
      store.RequestFinish();
      more = Pump(store, col, condition);
      assert(more.size() == 1 && more.front().timestamp == 300);
      online.insert(online.end(), more.begin(), more.end());
      assert(condition.IsSet(art::TLoop::kEndOfRun));
      assert(store.GetEntries() == 3);
   }
   {
      art::TEventCollection col; art::TConditionBit condition;
      col.Add(art::TLoop::kConditionName, &condition);
      art::TSamidareEventStore store;
      Configure(store, "InputFiles: ['" + a.string() + "', '" + b.string() + "']\nMapConfig: '" +
         config.string() + "'\nExpectedChipMask: 1\nEventWindowBefore: 1\nEventWindowAfter: 1\nReadChunkBytes: 61\n", col);
      assert(Pump(store, col, condition) == online); // Full ADC content, flags, board IDs and times.
   }
   // Finish must retain priority reads, and still drain if a board never appeared.
   {
      TSamidareShiftReader reader(60); reader.Add(a.string(), 1); reader.Add(b.string(), 2);
      reader.Finish();
      while (true) {
         const auto batch = reader.Next({2});
         assert(batch.board == 2);
         if (batch.finished) break;
      }
      unsigned blocks = 0;
      while (!reader.Done()) {
         const auto batch = reader.Next({99});
         assert(batch.board == 1);
         blocks += batch.blocks.size();
      }
      assert(blocks == 6);
   }
   // Explicit finish is a snapshot, not an unbounded chase of the writer.
   {
      TSamidareShiftReader reader(60); reader.Add(a.string(), 1); reader.Finish();
      Wave(a, 400);
      unsigned blocks = 0;
      while (!reader.Done()) blocks += reader.Next().blocks.size();
      assert(blocks == 6);
   }
   // Replacement and truncation must stop instead of silently replaying/mixing data.
   for (bool replace : {false, true}) {
      Wave(a, 500);
      TSamidareShiftReader reader(60); reader.Add(a.string(), 1); reader.Next();
      if (replace) { fs::rename(a, directory.path / "old.bin"); Wave(a, 500); }
      else { std::ofstream out(a, std::ios::trunc); }
      bool failed = false;
      try { reader.Next(); } catch (const std::runtime_error &) { failed = true; }
      assert(failed);
   }
   std::cout << "shift: partial frames, late board, append, idle, final drain, offline parity, replacement OK\n";
}
