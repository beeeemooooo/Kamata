// kamata_menu_tests: the menus' test module (docs/K8_PLAN.md 3.6). It runs a screen's machine free, from the entry state the oracle's trace holds, under the trace's pad words, and compares what it makes with the
// trace, tick by tick. No simulation, no disc, no GPU: the trace is data outside git and the executable is read only for the tables the kit takes as data.
//
//   kamata_menu_tests --walk W [--screen ID | --except ID,ID] [--from T --to T] [--first-diff] [--negative-control [--no-race-word-control] | --scene-control] [--list]
//
// W names a walk's table, tests/menu/walks/W.txt; without --screen every row of it runs in this one process (a failing row prints its own line and message, and the run goes on). The traces are under the folder KAMATA_MENU_TRACES; a row whose trace or executable is absent exits 77 (skipped, never passed); one that is there and unreadable
// exits 2. Exit 0: every row run passed (and for --negative-control, the plain row passed and each changed entry made it fail); 1: a row differs; 2: usage or a bad file.
#include <algorithm>
#include <chrono>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "menu/exe_image.h"
#include "menu/trace_reader.h"
#include "menu/walk_run.h"
#include "menu/walk_table.h"
#include "ui/menu/machine/menu_screen.h"

#ifndef KAMATA_MENU_WALKS_DIR
#define KAMATA_MENU_WALKS_DIR "tests/menu/walks"
#endif

namespace {

using namespace kamata::menutest;

int usage(const char* why) {
  std::fprintf(stderr, "kamata_menu_tests: %s\nusage: kamata_menu_tests --walk W [--screen ID | --except ID,ID] [--from T --to T] [--first-diff] [--negative-control [--no-race-word-control] | --scene-control] [--list]\n", why);
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  std::string walkName, screen, except;
  std::uint32_t from = 0, to = 0;
  bool haveFrom = false, haveTo = false, negative = false, sceneOnly = false, noRaceWord = false, list = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--walk" && i + 1 < argc) walkName = argv[++i];
    else if (a == "--screen" && i + 1 < argc) screen = argv[++i];
    else if (a == "--from" && i + 1 < argc) from = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10)), haveFrom = true;
    else if (a == "--to" && i + 1 < argc) to = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10)), haveTo = true;
    else if (a == "--except" && i + 1 < argc) except = std::string(",") + argv[++i] + ",";   // screens a whole-walk run leaves out (the CMake file says which and why)
    else if (a == "--first-diff") continue;   // the first difference is always what a failing row prints
    else if (a == "--negative-control") negative = true;
    else if (a == "--scene-control") negative = sceneOnly = true;
    else if (a == "--no-race-word-control") noRaceWord = true;   // a row whose race reads no lap count its pages show (the CMake line says why)
    else if (a == "--list") list = true;
    else return usage(("unknown argument " + a).c_str());
  }
  if (walkName.empty()) return usage("--walk is required");
  if (noRaceWord && (sceneOnly || !negative)) return usage("--no-race-word-control goes with --negative-control (the scene's control has no race word to leave out)");

  WalkFile walk;
  std::string error;
  if (!loadWalkTable(KAMATA_MENU_WALKS_DIR, walkName, walk, error)) return usage(error.c_str());
  if (list) {
    for (const WalkRow& row : walk.rows) std::printf("%s %u %u\n", row.screen.c_str(), row.from, row.to);
    return 0;
  }

  const char* tracesFolder = std::getenv("KAMATA_MENU_TRACES");
  if (!tracesFolder) {
    std::printf("menu_walk %s: SKIPPED, KAMATA_MENU_TRACES is not set\n", walkName.c_str());
    return 77;
  }
  // Only a file that is not there skips the walk; one that is there and cannot be read is a failure, never a silent pass.
  const std::string tracePath = std::string(tracesFolder) + "/" + walk.trace;
  if (!std::ifstream(tracePath).good()) {
    std::printf("menu_walk %s: SKIPPED, %s is not there\n", walkName.c_str(), tracePath.c_str());
    return 77;
  }
  MenuTrace trace;
  if (!trace.open(tracePath, error)) return usage(error.c_str());
  const std::string exePath = ExeImage::pathFromEnvironment();
  if (exePath.empty() || !std::ifstream(exePath).good()) {
    std::printf("menu_walk %s: SKIPPED, the executable is needed for the kit's tables (KAMATA_MENU_EXE or KAMATA_DISC_FOLDER)\n", walkName.c_str());
    return 77;
  }
  ExeImage exe;
  if (!exe.open(exePath, error)) return usage(error.c_str());

  int failures = 0, ran = 0, skipped = 0;
  for (const WalkRow& row : walk.rows) {
    if (!screen.empty() && row.screen != screen) continue;
    if (!except.empty() && except.find("," + row.screen + ",") != std::string::npos) continue;
    RunOptions options;
    std::string skipWhy;
    if (!optionsOfRow(row, options, skipWhy)) {
      std::printf("menu_walk %s %s %u..%u: SKIPPED, %s\n", walkName.c_str(), row.screen.c_str(), row.from, row.to, skipWhy.c_str());
      ++skipped;
      continue;
    }
    if (haveFrom) options.from = from;
    if (haveTo) options.to = to;
    const auto start = std::chrono::steady_clock::now();
    const RowResult result = runRow(trace, exe, walk, options);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    ++ran;
    std::printf("menu_walk %s %s %u..%u: %s: %llu ticks, %llu calls, %llu sounds, %llu draws, %llu words compared", walkName.c_str(), row.screen.c_str(),
                options.from, options.to, result.passed ? "PASS" : "FAIL", static_cast<unsigned long long>(result.ticks), static_cast<unsigned long long>(result.callsCompared),
                static_cast<unsigned long long>(result.soundsCompared), static_cast<unsigned long long>(result.drawsCompared), static_cast<unsigned long long>(result.wordsCompared));
    if (!row.card.empty()) std::printf(", %llu card calls", static_cast<unsigned long long>(result.cardCallsCompared));
    if (!row.cardWritten.empty()) std::printf(", %llu bytes of the saved file", static_cast<unsigned long long>(result.cardFileBytesCompared));
    if (!row.helpers.empty()) std::printf(", %llu helper calls", static_cast<unsigned long long>(result.helperCallsCompared));
    if (!row.unloggedPolls.empty()) std::printf(", %llu unlogged status polls skipped", static_cast<unsigned long long>(result.statusPollsUnlogged));
    std::printf(", %.3f s\n", seconds);
    if (!result.passed) {
      ++failures;
      std::printf("  %s\n", result.message.c_str());
      continue;
    }
    if (!negative) continue;
    // The negative control: the plain row passed (above); each change of the entry must now make it fail.
    // K8 results scenes: `--scene-control` runs the award scene's own control only (a row that starts inside a scene, where the entry's fade and selection are settled).
    const std::initializer_list<Perturbation> general = {Perturbation::FadeTimer, Perturbation::Selection, Perturbation::HintStrip, Perturbation::Record, Perturbation::ScreenWord, Perturbation::RaceWord, Perturbation::LapTime};
    const std::initializer_list<Perturbation> scene = {Perturbation::SceneTimer};
    for (const Perturbation p : sceneOnly ? scene : general) {
      if (p == Perturbation::Record && !row.record) continue;   // only a row that compares the record
      if (p == Perturbation::RaceWord && row.scope.entry == 0) continue;   // only a race-side row reads the race's words
      if (p == Perturbation::RaceWord && noRaceWord) continue;
      if (p == Perturbation::RaceWord && kamata::ui::menu::isEndingScreen(row.screen)) continue;   // K8: an attract-list handler (the ending) is scoped but no race is around it
      if (p == Perturbation::LapTime && row.screen == "replay_offer") continue;   // K8 RP: the replay overlay shows no lap time (it reads the lap words, which the race word control changes)
      if (p == Perturbation::ScreenWord && (mirroredPool(row.screen).addresses.empty() || mirroredPool(row.screen).controlErasedAtEntry)) continue;   // only a screen that keeps the game's words in its pool (the pause, the options' screens: walk_run.h)
      options.perturbation = p;
      const RowResult changed = runRow(trace, exe, walk, options);
      if (p == Perturbation::LapTime && !changed.lapTimeApplied) continue;   // a race with no lap run: the control does not apply (K8 R8)
      const bool noticed = !changed.passed;
      const char* name = p == Perturbation::FadeTimer ? "fade timer" : p == Perturbation::Selection ? "selection" : p == Perturbation::HintStrip ? "hint strip position" : p == Perturbation::ScreenWord ? "screen word" : p == Perturbation::RaceWord ? "race word (lap count)" : p == Perturbation::LapTime ? "lap time (first lap, +1 ms)" : p == Perturbation::SceneTimer ? "scene counter (+1)" : "record";
      std::printf("  negative control %s: %s%s\n", name, noticed ? "noticed: " : "NOT noticed", noticed ? changed.message.c_str() : "");
      if (!noticed) ++failures;
    }
  }
  if (ran == 0 && skipped != 0) return 77;
  if (ran == 0) return usage("no row matched");
  if (failures != 0) return 1;
  return skipped != 0 ? 77 : 0;
}
