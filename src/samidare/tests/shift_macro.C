// Run from the workdir: artemis -l -b -q src/samidare/tests/shift_macro.C
#include "../../../macro/shift.C"
#include "fixtures.h"
#include "TFile.h"
#include "TTree.h"
#include "TH1.h"
#include <stdexcept>

namespace shift_macro_test {
namespace fs = std::filesystem;
class PaintCounter : public TObject {
public:
   void Paint(Option_t *) override { ++paints; }
   unsigned paints = 0;
};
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
      const auto excludedFile = dir / "excluded.txt";
      const auto writeExclusions = [&](const std::string &contents) {
         std::ofstream out(excludedFile); out << contents;
         return excludedFile.string();
      };
      Check(samidare_shift::ReadBoards(registry.string(), "all", writeExclusions("# disconnected\r\n\r\n 2\r\n3 2 # duplicate\r\n")) == "['1']", "multiple exclusions");
      Check(samidare_shift::ReadBoards(registry.string(), "recoil beam", writeExclusions("2")) == "['1']", "group exclusion");
      Check(samidare_shift::ReadBoards(registry.string(), "recoil", writeExclusions("3")) == "['1']", "exclusion outside group");
      for (const auto &contents : {"", "# no exclusions\n\n"})
         Check(samidare_shift::ReadBoards(registry.string(), "all", writeExclusions(contents)) == "['1', '2', '3']", "empty exclusions");
      bool missingExclusionsRejected = false;
      try { samidare_shift::ReadBoards(registry.string(), "all", (dir / "missing.txt").string()); }
      catch (const std::exception &) { missingExclusionsRejected = true; }
      Check(missingExclusionsRejected, "missing exclusion file accepted");
      for (const auto &excluded : {"4", "xyz", "0x2", "123456789ab", "1 2 3"}) {
         bool rejected = false;
         try { samidare_shift::ReadBoards(registry.string(), "all", writeExclusions(excluded)); }
         catch (const std::exception &) { rejected = true; }
         Check(rejected, "invalid or empty exclusion selection accepted");
      }
      { std::ofstream out(dir / "hex.csv"); out << "board_id,ip_address,detector_name\nAB,,recoil\nCD,,beam\n"; }
      Check(samidare_shift::ReadBoards((dir / "hex.csv").string(), "all", writeExclusions("ab")) == "['CD']", "case-insensitive exclusion");
      bool missingRejected = false;
      try { samidare_shift::ReadBoards((dir / "missing.csv").string(), "all"); }
      catch (const std::exception &) { missingRejected = true; }
      Check(missingRejected, "missing registry accepted");
      { std::ofstream out(dir / "map"); out << "63 0 1 0 0\n63 1 2 0 0\n63 2 3 0 0\n"; }
      { std::ofstream out(dir / "conf"); out << (dir / "map").string() << " 1\n"; }
      { std::ofstream out(dir / "hist.yaml"); out <<
         "group:\n  - name: monitor\n    title: monitor\n    contents:\n"
         "      - name: events\n        title: events\n        x: [samidareEventInfo.timestamp, 10, 0, 1000]\n"; }
      { std::ofstream out(dir / "shift.yaml"); out <<
         "Processor:\n  - name: input\n    type: art::TSamidareShiftEventStore\n    parameter:\n"
         "      InputDirectory: @INPUT_DIRECTORY@\n      RunName: @RUN_NAME@\n      MapConfig: " << (dir / "conf").string() <<
         "\n      ExpectedBoards: @EXPECTED_BOARDS@\n      ExcludedBoards: @EXCLUDED_BOARDS@\n      AnalysisMode: @ANALYSIS_MODE@\n      ExpectedChipMask: 1\n      SliceMs: 1000\n"
         "  - name: hist\n    type: art::TTreeProjectionProcessor\n    parameter:\n      FileName: " << (dir / "hist.yaml").string() <<
         "\n      OutputFilename: @HIST_FILE@\n  - name: tree\n    type: art::TOutputTreeProcessor\n    parameter:\n      FileName: @TREE_FILE@\n"; }
      const auto input = dir / "input";
      const auto first = input / "run_001_1.bin";
      // Existing older run must not be analyzed on startup.
      Wave(input / "old_1.bin", 50); gSystem->Sleep(5);
      Wave(first, 100); Wave(first, 200);
      const auto excludedInput = input / "run_001_2.bin";
      { std::ofstream out(excludedInput); } // Excluded empty files must not block events.
      writeExclusions("2\n3\n");
      shift(input.c_str(), (dir / "output").c_str(), 50, 60, (dir / "shift.yaml").c_str(), "all", registry.c_str(), excludedFile.c_str());
      Check(bool(samidare_shift::monitor), "monitor missing");
      samidare_shift::monitor->TurnOff(); // Drive the same callback deterministically.
      Tick();
      Check(art::TSamidareShiftEventStore::Current() && art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "initial entries");
      auto *liveDirectory = gROOT->GetDirectory("shift_current/monitor");
      Check(liveDirectory, "live histogram directory missing");
      auto *liveHistogram = dynamic_cast<TH1 *>(liveDirectory->Get("events"));
      Check(liveHistogram && liveHistogram->GetEntries() == 1, "live histogram initial count");
      TCanvas firstCanvas("shift_test_first", "first", 400, 300);
      firstCanvas.Divide(2, 1);
      auto *nested = firstCanvas.cd(1);
      nested->Divide(1, 2);
      nested->cd(1);
      liveHistogram->Draw();
      PaintCounter firstPaint;
      firstPaint.Draw("same");
      TCanvas secondCanvas("shift_test_second", "second", 400, 300);
      secondCanvas.cd();
      liveHistogram->Draw();
      PaintCounter secondPaint;
      secondPaint.Draw("same");
      samidare_shift::RefreshCanvases();
      const auto firstPaints = firstPaint.paints, secondPaints = secondPaint.paints;
      auto *selectedPad = firstCanvas.cd(2); // Neither histogram is selected.
      liveDirectory->cd();
      Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "idle duplicate");
      Wave(excludedInput, 100); // Later writes to an excluded board remain ignored.
      Wave(first, 300); Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 2, "append entries");
      Check(liveHistogram->GetEntries() == 2, "live histogram append count");
      Check(firstPaint.paints > firstPaints && secondPaint.paints > secondPaints,
            "all canvases and nested pads must repaint on append");
      Check(gPad == selectedPad, "timer changed selected pad");
      Check(gDirectory == liveDirectory, "timer changed histogram browsing directory");
      Wave(input / "run_002_1.bin", 400); Wave(input / "run_002_1.bin", 500);
      Tick(); Tick(); Tick();
      Check(art::TSamidareShiftEventStore::Current() &&
            std::string(art::TSamidareShiftEventStore::Current()->GetRunName()) == "run_002", "rotation");
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "new run reset");
      auto *rotatedHistogram = gROOT->Get("shift_current/monitor/events");
      Check(rotatedHistogram && nested->GetPad(1)->GetListOfPrimitives()->FindObject(rotatedHistogram) &&
            secondCanvas.GetListOfPrimitives()->FindObject(rotatedHistogram), "display did not follow run rotation");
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
      // Exercise mode substitution through the macro and histogram processor.
      const auto availableInput = dir / "available_input";
      fs::create_directory(availableInput);
      Wave(availableInput / "live_1.bin", 100); Wave(availableInput / "live_1.bin", 200);
      { std::ofstream out(availableInput / "live_2.bin"); }
      shift(availableInput.c_str(), (dir / "available_output").c_str(), 50, 60,
            (dir / "shift.yaml").c_str(), "all", registry.c_str(), "", "available");
      Check(samidare_shift::monitor->Active(), "available monitor missing");
      samidare_shift::monitor->TurnOff();
      Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 1, "available empty/absent board progress");
      Wave(availableInput / "live_2.bin", 100); Wave(availableInput / "live_2.bin", 200);
      Tick();
      Check(art::TSamidareShiftEventStore::Current()->GetEntries() == 2, "available late board");
      shift_stop(); Tick();
      Check(!samidare_shift::monitor->Active(), "available stop");
      auto availableHist = dir / "available_output" / "live.hist.root";
      if (!fs::exists(availableHist)) availableHist += "0";
      TFile saved(availableHist.c_str());
      auto *histogram = dynamic_cast<TH1 *>(saved.Get("monitor/events"));
      Check(histogram && histogram->GetEntries() == 4, "available histogram counts");
      Info("shift_macro_test", "PASS: append, idle, rotation, histogram/tree counts, graceful stop (%s)", dir.c_str());
   } catch (const std::exception &error) {
      Error("shift_macro_test", "%s", error.what()); gSystem->Exit(1);
   }
}
