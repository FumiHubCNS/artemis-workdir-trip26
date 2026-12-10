// Run from the workdir: artemis -l -b -q src/samidare/tests/shift_macro.C
#include "../../../macro/shift.C"
#include "fixtures.h"
#include "TFile.h"
#include "TTree.h"
#include "TH1.h"
#include <stdexcept>

namespace shift_macro_test {
namespace fs = std::filesystem;
void Check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
void Wave(const fs::path &path, std::uint64_t time)
{
   std::ofstream out(path, std::ios::binary | std::ios::app);
   for (unsigned i = 0; i < 2; ++i) {
      const auto frame = Frame(0, i, time + i * 32);
      out.write(reinterpret_cast<const char *>(frame.data()), frame.size());
   }
}
void Tick()
{
   gSystem->Sleep(65);
   samidare_shift::monitor->Notify();
}
}
void shift_macro()
{
   using namespace shift_macro_test;
   try {
      char pattern[] = "/tmp/samidare-shift-macro-XXXXXX";
      const fs::path dir = ::mkdtemp(pattern);
      fs::create_directory(dir / "input");
      const auto registry = dir / "boards.csv";
      { std::ofstream out(registry); out << "board_id,ip_address,detector_name\r\n1,,recoil\r\n2,,beam\r\n3,,ssd\r\n"; }
      Check(samidare_shift::ReadBoards(registry.string(), "all") == "['1', '2', '3']", "all selection");
      Check(samidare_shift::ReadBoards(registry.string(), "recoil") == "['1']", "single selection");
      Check(samidare_shift::ReadBoards(registry.string(), " recoil  beam recoil ") == "['1', '2']", "combined selection");
      for (const auto &selection : {"", "unknown", "recoil unknown", "all unknown"}) {
         bool rejected = false;
         try { samidare_shift::ReadBoards(registry.string(), selection); }
         catch (const std::exception &) { rejected = true; }
         Check(rejected, "invalid selection accepted");
      }
      bool missingRejected = false;
      try { samidare_shift::ReadBoards((dir / "missing.csv").string(), "all"); }
      catch (const std::exception &) { missingRejected = true; }
      Check(missingRejected, "missing registry accepted");
      { std::ofstream out(dir / "map"); out << "63 0 1 0 0\n"; }
      { std::ofstream out(dir / "conf"); out << (dir / "map").string() << " 1\n"; }
      { std::ofstream out(dir / "hist.yaml"); out <<
         "group:\n  - name: monitor\n    title: monitor\n    contents:\n"
         "      - name: events\n        title: events\n        x: [samidareEventInfo.timestamp, 10, 0, 1000]\n"; }
      { std::ofstream out(dir / "shift.yaml"); out <<
         "Processor:\n  - name: input\n    type: art::TSamidareShiftEventStore\n    parameter:\n"
         "      InputDirectory: @INPUT_DIRECTORY@\n      RunName: @RUN_NAME@\n      MapConfig: " << (dir / "conf").string() <<
         "\n      ExpectedBoards: @EXPECTED_BOARDS@\n      ExpectedChipMask: 1\n      SliceMs: 1000\n"
         "  - name: hist\n    type: art::TTreeProjectionProcessor\n    parameter:\n      FileName: " << (dir / "hist.yaml").string() <<
         "\n      OutputFilename: @HIST_FILE@\n  - name: tree\n    type: art::TOutputTreeProcessor\n    parameter:\n      FileName: @TREE_FILE@\n"; }
      const auto input = dir / "input";
      const auto first = input / "run_001_1.bin";
      // Existing older run must not be analyzed on startup.
      Wave(input / "old_1.bin", 50); gSystem->Sleep(5);
      Wave(first, 100); Wave(first, 200);
      shift(input.c_str(), (dir / "output").c_str(), 50, 60, (dir / "shift.yaml").c_str(), "recoil", registry.c_str());
      Check(bool(samidare_shift::monitor), "monitor missing");
      samidare_shift::monitor->TurnOff(); // Drive the same callback deterministically.
      Tick();
      Check(art::TSamidareShiftEventStore::Current() && art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "initial entries");
      Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "idle duplicate");
      Wave(first, 300); Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 2, "append entries");
      Wave(input / "run_002_1.bin", 400); Wave(input / "run_002_1.bin", 500);
      Tick(); Tick(); Tick();
      Check(art::TSamidareShiftEventStore::Current() &&
            std::string(art::TSamidareShiftEventStore::Current()->GetRunName()) == "run_002", "rotation");
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "new run reset");
      Tick(); // Stop while already waiting, with no new file signature.
      Check(art::TSamidareShiftEventStore::Current()->IsWaiting(), "expected idle before stop");
      shift_stop(); Tick();
      Check(!samidare_shift::monitor->Active(), "stop did not finish");
      Check(art::TLoopManager::Instance()->GetEntries() == 0, "loop not released");
      unsigned count = 0;
      for (const std::string name : {"run_001", "run_002"}) {
            const int expected = name == "run_001" ? 3 : 2;
            const auto resolve = [&](const std::string &suffix) {
               auto path = dir / "output" / (name + suffix);
               if (!fs::exists(path)) path += "0"; // MPI rank suffix, as in catm.
               Check(fs::exists(path), "run-named output missing");
               return path;
            };
            TFile hist(resolve(".hist.root").c_str());
            auto *h = dynamic_cast<TH1 *>(hist.Get("monitor/events"));
            Check(h && h->GetEntries() == expected, "histogram accumulation/reset");
            TFile treeFile(resolve(".tree.root").c_str());
            auto *tree = dynamic_cast<TTree *>(treeFile.Get("tree"));
            Check(tree && tree->GetEntries() == expected, "tree accumulation/reset");
      }
      for (const auto &file : fs::directory_iterator(dir / "output")) {
         Check(file.is_regular_file(), "unexpected output subdirectory");
         ++count;
      }
      Check(count == 4, "expected exactly two ROOT files per run");
      Info("shift_macro_test", "PASS: append, idle, rotation, histogram/tree counts, graceful stop (%s)", dir.c_str());
   } catch (const std::exception &error) {
      Error("shift_macro_test", "%s", error.what()); gSystem->Exit(1);
   }
}
