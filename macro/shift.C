#include "TSamidareShiftEventStore.h"
#include "TSamidareShiftReader.h"
#include "TLoopManager.h"
#include "TDirectoryFile.h"
#include "TFolder.h"
#include "TTimer.h"
#include "TROOT.h"
#include "TSystem.h"
#include "TVirtualPad.h"
#include "TCanvas.h"
#include "TH1.h"
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <set>

namespace samidare_shift {
using Clock = std::chrono::steady_clock;
inline void MarkPadsModified(TVirtualPad *pad)
{
   TIter next(pad->GetListOfPrimitives());
   while (auto *object = next())
      if (auto *child = dynamic_cast<TVirtualPad *>(object)) MarkPadsModified(child);
   pad->Modified();
}
inline void RefreshCanvases()
{
   TVirtualPad::TContext context;
   TIter next(gROOT->GetListOfCanvases());
   while (auto *object = next()) {
      auto *canvas = dynamic_cast<TCanvas *>(object);
      if (!canvas) continue;
      MarkPadsModified(canvas);
      canvas->Update();
   }
}
inline std::string Quote(const std::string &value)
{
   std::string result = "'";
   for (char c : value) { result += c; if (c == '\'') result += c; }
   return result + "'";
}
// The registry uses unquoted board_id,ip_address,detector_name fields.
inline std::string ReadBoards(const std::string &path, const std::string &selection,
                              const std::string &excludedBoardFile = "",
                              std::string *excludedBoards = nullptr)
{
   const auto trim = [](const std::string &value) {
      const auto first = value.find_first_not_of(" \t\r\n");
      return first == std::string::npos ? std::string{} :
         value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
   };
   std::set<std::uint64_t> excluded;
   if (!excludedBoardFile.empty()) {
      std::ifstream exclusions(excludedBoardFile);
      if (!exclusions) throw std::runtime_error("Cannot open excluded board file: " + excludedBoardFile);
      unsigned lineNumber = 0;
      for (std::string line; std::getline(exclusions, line);) {
         ++lineNumber;
         std::istringstream ids(line.substr(0, line.find('#')));
         for (std::string id; ids >> id;) {
            if (id.size() > 10 || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
               throw std::invalid_argument("Invalid excluded board ID: " + id + " at " +
                                           excludedBoardFile + ":" + std::to_string(lineNumber));
            excluded.insert(std::stoull(id, nullptr, 16));
         }
      }
      if (exclusions.bad()) throw std::runtime_error("Cannot read excluded board file: " + excludedBoardFile);
   }
   std::set<std::string> requested, available;
   std::istringstream names(selection);
   for (std::string name; names >> name;) requested.insert(name);
   if (requested.empty()) throw std::invalid_argument("Select board groups (all, recoil, beam, ssd)");
   std::ifstream input(path);
   if (!input) throw std::runtime_error("Cannot open board registry: " + path);
   std::string line;
   if (!std::getline(input, line) || trim(line) != "board_id,ip_address,detector_name")
      throw std::runtime_error("Invalid board registry header: " + path);
   std::set<std::uint64_t> seen;
   std::string result = "[";
   unsigned lineNumber = 1;
   while (std::getline(input, line)) {
      ++lineNumber;
      if (trim(line).empty()) continue;
      const auto first = line.find(',');
      const auto last = first == std::string::npos ? first : line.find(',', first + 1);
      if (last == std::string::npos || line.find(',', last + 1) != std::string::npos)
         throw std::runtime_error("Invalid board registry row: " + path + ":" + std::to_string(lineNumber));
      const auto id = trim(line.substr(0, first));
      const auto group = trim(line.substr(last + 1));
      if (id.empty() || id.size() > 10 || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos || group.empty())
         throw std::runtime_error("Invalid board ID or group: " + path + ":" + std::to_string(lineNumber));
      if (!seen.insert(std::stoull(id, nullptr, 16)).second)
         throw std::runtime_error("Duplicate board ID in registry: " + id);
      available.insert(group);
      if ((requested.count("all") || requested.count(group)) &&
          !excluded.count(std::stoull(id, nullptr, 16))) {
         if (result.size() > 1) result += ", ";
         result += Quote(id);
      }
   }
   if (input.bad()) throw std::runtime_error("Cannot read board registry: " + path);
   for (const auto &name : requested)
      if (name != "all" && !available.count(name))
         throw std::invalid_argument("Unknown board group: " + name);
   for (const auto id : excluded)
      if (!seen.count(id)) {
         std::ostringstream message;
         message << "Unknown excluded board ID: " << std::hex << id;
         throw std::invalid_argument(message.str());
      }
   if (result == "[") throw std::runtime_error("No boards selected from: " + path);
   if (excludedBoards) {
      std::ostringstream yaml;
      yaml << '[';
      bool first = true;
      for (const auto id : excluded) {
         if (!first) yaml << ", ";
         yaml << '\'' << std::hex << id << '\'';
         first = false;
      }
      yaml << ']';
      *excludedBoards = yaml.str();
   }
   return result + "]";
}
class Monitor : public TTimer {
public:
   Monitor(std::string input, std::string output, int poll, int settle,
           std::string steering, std::string boards, std::string excludedBoards, std::string mode)
      : TTimer(poll, kTRUE), fInput(std::filesystem::absolute(input).string()),
        fSteering(std::move(steering)), fBoards(std::move(boards)),
        fExcludedBoards(std::move(excludedBoards)), fMode(std::move(mode)), fSettle(settle)
   {
      if (fMode != "strict" && fMode != "available") throw std::invalid_argument("Mode must be strict or available");
      if (poll < 50 || settle < poll) throw std::invalid_argument("Require pollMs >= 50 and settleMs >= pollMs");
      if (art::TLoopManager::Instance()->GetEntries()) throw std::runtime_error("Terminate the existing analysis loop before shift()");
      const auto runs = art::samidare::ScanShiftRuns(fInput);
      std::filesystem::create_directories(output);
      fOutput = std::filesystem::absolute(output).string();
      // Existing old runs are not replayed. Start with the most recently modified run.
      auto latest = runs.end();
      for (auto it = runs.begin(); it != runs.end(); ++it) {
         fSeen.insert(it->first);
         if (latest == runs.end() || it->second.modified >= latest->second.modified) latest = it;
      }
      if (latest != runs.end()) fPending.push_back({latest->first, Clock::now()});
      Info("shift", "Watching %s; output %s; stop with shift_stop()", fInput.c_str(), fOutput.c_str());
   }
   bool Active() const { return fActive; }
   void RequestStop()
   {
      fStop = true;
      fPending.clear();
      Info("shift", "Stop requested; draining current run on the next timer tick");
   }
   Bool_t Notify() override
   {
      if (!fActive) return kFALSE;
      // A timer must not move the user's histogram browsing directory. ROOT's
      // context also handles that directory being deleted during run rotation.
      TDirectory::TContext directoryContext;
      try { Tick(); }
      catch (const std::exception &error) {
         Error("shift", "%s; monitoring stopped", error.what());
         Close(); fActive = false;
      }
      if (fActive) Reset(); else TurnOff();
      return kTRUE;
   }
private:
   struct Pending { std::string name; Clock::time_point discovered; };
   struct View { TVirtualPad *pad; std::string path, option; };
   std::vector<View> fViews;
   void SaveViews(TVirtualPad *pad)
   {
      auto *objects = pad->GetListOfPrimitives();
      TIter next(objects);
      while (auto *object = next()) {
         if (auto *child = dynamic_cast<TVirtualPad *>(object)) SaveViews(child);
         auto *hist = dynamic_cast<TH1 *>(object);
         if (!hist) continue;
         std::string path = hist->GetName();
         auto *directory = hist->GetDirectory();
         while (directory && directory != fDirectory && directory != gROOT) {
            path = std::string(directory->GetName()) + "/" + path;
            directory = directory->GetMotherDir();
         }
         if (directory == fDirectory)
            fViews.push_back({pad, path, next.GetOption()});
      }
   }
   void RestoreViews(TVirtualPad *pad)
   {
      // Visit only live pads: a canvas may have been closed between runs.
      TIter next(pad->GetListOfPrimitives());
      while (auto *object = next())
         if (auto *child = dynamic_cast<TVirtualPad *>(object)) RestoreViews(child);
      for (const auto &view : fViews) {
         if (view.pad != pad) continue;
         auto *hist = dynamic_cast<TH1 *>(fDirectory->Get(view.path.c_str()));
         if (hist) pad->GetListOfPrimitives()->Add(hist, view.option.c_str());
      }
   }
   void Start(const std::string &run)
   {
      const auto output = std::filesystem::path(fOutput);
      gROOT->cd();
      fDirectory = new TDirectoryFile("shift_current", run.c_str());
      fDirectory->cd();
      std::set<TObject *> existing;
      TIter before(gROOT->GetList());
      while (auto *object = before()) existing.insert(object);
      std::map<std::string, std::string> replace{
         {"INPUT_DIRECTORY", Quote(fInput)}, {"RUN_NAME", Quote(run)},
         {"TREE_FILE", Quote((output / (run + ".tree.root")).string())},
         {"HIST_FILE", Quote((output / (run + ".hist.root")).string())}, {"EXPECTED_BOARDS", fBoards},
         {"EXCLUDED_BOARDS", fExcludedBoards}, {"ANALYSIS_MODE", Quote(fMode)}};
      fLoop = art::TLoopManager::Instance()->Add(fSteering.c_str(), &replace);
      // TTreeProjGroup creates its top-level histogram directories under gROOT,
      // regardless of gDirectory. Adopt only the groups created by this run.
      std::vector<TDirectory *> groups;
      TIter after(gROOT->GetList());
      while (auto *object = after())
         if (!existing.count(object))
            if (auto *directory = dynamic_cast<TDirectory *>(object)) groups.push_back(directory);
      for (auto *directory : groups) {
         gROOT->Remove(directory); directory->SetMother(fDirectory); fDirectory->Append(directory);
      }
      if (!fLoop) throw std::runtime_error("Cannot initialize shift steering");
      if (!art::TSamidareShiftEventStore::Current()) throw std::runtime_error("Steering must contain TSamidareShiftEventStore");
      TIter canvases(gROOT->GetListOfCanvases());
      while (auto *object = canvases())
         if (auto *pad = dynamic_cast<TVirtualPad *>(object)) RestoreViews(pad);
      fViews.clear();
      fRun = run; fSignature.clear(); fChanged = Clock::now();
      Info("shift", "RunName=%s -> %s", run.c_str(), output.c_str());
   }
   void Close()
   {
      fViews.clear();
      if (fDirectory && !fStop && !fPending.empty()) {
         TIter canvases(gROOT->GetListOfCanvases());
         while (auto *object = canvases())
            if (auto *pad = dynamic_cast<TVirtualPad *>(object)) SaveViews(pad);
      }
      // ARTEMIS shares one analysisInfo object between the folder and output
      // directories. Detach it before TOutputTreeProcessor closes its TFile,
      // otherwise the next run finds a dangling pointer in /artemis.
      auto *top = dynamic_cast<TFolder *>(gROOT->FindObject("/artemis"));
      TObject *info = fDirectory ? fDirectory->GetList()->FindObject("analysisInfo") : nullptr;
      if (info) {
         fDirectory->Remove(info);
         TIter files(gROOT->GetListOfFiles());
         while (auto *file = dynamic_cast<TDirectory *>(files())) file->Remove(info);
         if (top) top->Remove(info);
      }
      if (fLoop) {
         art::TLoopManager::Instance()->Terminate();
         fLoop = nullptr;
      }
      gROOT->cd();
      delete fDirectory; fDirectory = nullptr;
      delete info;
      fRun.clear();
   }
   void Tick()
   {
      const auto now = Clock::now();
      const auto runs = art::samidare::ScanShiftRuns(fInput);
      std::vector<std::pair<std::string, std::filesystem::file_time_type>> fresh;
      if (!fStop) for (const auto &run : runs)
         if (fSeen.insert(run.first).second) fresh.push_back({run.first, run.second.modified});
      std::sort(fresh.begin(), fresh.end(), [](const auto &a, const auto &b) {
         return a.second == b.second ? a.first < b.first : a.second < b.second;
      });
      for (const auto &run : fresh) fPending.push_back({run.first, now});
      if (!fLoop && !fPending.empty() && now - fPending.front().discovered >= fSettle) {
         Start(fPending.front().name); fPending.pop_front();
      }
      if (!fLoop) { if (fStop) fActive = false; return; }
      auto *store = art::TSamidareShiftEventStore::Current();
      if (!store) throw std::runtime_error("Shift processor disappeared");
      const auto current = runs.find(fRun);
      if (current == runs.end()) throw std::runtime_error("Active run disappeared: " + fRun);
      const bool changed = fSignature != current->second.signature;
      if (changed) {
         fSignature = current->second.signature; fChanged = now;
      }
      if (fStop || (!fPending.empty() && now - fChanged >= fSettle &&
                    now - fPending.front().discovered >= fSettle)) store->RequestFinish();
      if (store->IsError()) throw std::runtime_error(store->GetErrorMessage());
      if (!changed && store->IsWaiting()) return;
      fDirectory->cd();
      // Synchronous and bounded: no worker thread races with ROOT graphics or rotation.
      fLoop->Resume();
      if (store->IsError()) throw std::runtime_error(store->GetErrorMessage());
      fDirectory->cd();
      RefreshCanvases();
      fDirectory->cd();
      if (fLoop->IsDone()) {
         Close();
         if (fStop) fActive = false;
      }
   }
   std::string fInput, fOutput, fSteering, fBoards, fExcludedBoards, fMode, fRun, fSignature;
   std::chrono::milliseconds fSettle;
   Clock::time_point fChanged;
   std::set<std::string> fSeen;
   std::deque<Pending> fPending;
   art::TLoop *fLoop = nullptr;
   TDirectoryFile *fDirectory = nullptr;
   bool fStop = false, fActive = true;
};
std::unique_ptr<Monitor> monitor;
}

void shift(const char *input = "rawdata", const char *output = "output",
           int pollMs = 1000, int settleMs = 3000,
           const char *steering = "steering/shift.tmpl.yaml", const char *boardGroups = "all",
           const char *boardFile = "conf/map/samidare/board_id.csv",
           const char *excludedBoardFile = "", const char *mode = "available")
{
   if (samidare_shift::monitor && samidare_shift::monitor->Active()) {
      Error("shift", "Already monitoring; use shift_stop() first"); return;
   }
   try {
      std::string excludedBoards;
      const auto expectedBoards = samidare_shift::ReadBoards(boardFile, boardGroups, excludedBoardFile, &excludedBoards);
      Info("shift", "Board groups=%s; registry=%s; exclusion file=%s; boards=%s", boardGroups, boardFile, excludedBoardFile, expectedBoards.c_str());
      samidare_shift::monitor = std::make_unique<samidare_shift::Monitor>(input, output, pollMs, settleMs, steering, expectedBoards, excludedBoards, mode);
      samidare_shift::monitor->TurnOn();
   } catch (const std::exception &error) { Error("shift", "%s", error.what()); }
}
void shift_stop()
{
   if (samidare_shift::monitor) samidare_shift::monitor->RequestStop();
}
