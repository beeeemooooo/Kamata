// The HUD's facts from the oracle's state, tick by tick, over a K6 recording (K6 M4, docs/behaviour/hud.md 3, docs/K6_PLAN.md 3): for every tick of the recording's full-state trace (`ticks.kotk`
// with its base `tree.kotr`) `SimState` is loaded from the oracle's image at the end of the tick, `sim::stepHud` makes the tick's HUD calls over it, the real `host::ViewAdapter` folds
// them into the HUD facts of each player, and the facts are compared with the oracle's own HUD records at the end of the same tick: the second trace `ticks.kotk` of `k6-<tag>-hud` (the same
// forced run with only the HUD's records in its ranges: `tools/study/k6/k6_mode_runs.py hud TAG`; the recording's own ranges hold none). Record A of player p is at `*(0x335020 + 4 p)`, B at
// `*(0x335028 + 4 p)` (hud.md 2). A time is compared as it is (the end of the tick: no random digit to mask). Compared per player: manual, gear, place, shown speed, revs, best lap, total, countdown,
// the lap rows, the lap row count (record B +0xC) and the car count (B +4) against `ViewFacts::carCount`; the run's own sameness is checked too: car 0's position words (0x1DB2AC0) of the HUD trace against the recording's at every tick. In race mode 6 the second player's facts are `views[1].hud`.
//
//   v1_hud_trace_lockstep <ticks.kotk> <tree.kotr> <hud ticks.kotk> [--expect <file> --name <recording>] [--show K]
//   exit 0 when no compared tick differs (with --expect: when the run equals the recording's line in the file), 1 a difference, 2 an error, 77 no file or no disc.
//   The expectations file has one line per recording: `<name> ticks=N exact=N differing=N first=<tick>:<fact> | -`.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "disc_race_data.h"
#include "host/view_adapter.h"
#include "sim/car_draw_frames.h"
#include "read_file.h"
#include "sim/hud_driver.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "trace_image.h"

namespace {

namespace sim = kamata::sim;
namespace v1 = kamata::v1;
namespace view = kamata::view;
namespace host = kamata::host;

constexpr std::uint32_t kCarZeroPosition = 0x1DB2AC0;   // car 0's position words, in both traces' ranges
constexpr std::uint32_t kRecordA = 0x335020, kRecordB = 0x335028, kPlayerList = 0x1DBFD18, kGameMode = 0x1DC0140;

struct SilentSigns {
  void startSignVoice(std::int32_t) {}
};

std::uint32_t get32(std::span<std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}

std::vector<std::string> g_ignored;   // facts left out of the comparison (--ignore NAME: a fact the recording's forced load makes meaningless, said where it is used)

struct Difference {
  std::string fact;
  std::int32_t ours = 0, theirs = 0;
};

// One player's facts against the record words; appends the differences.
void compare(const view::HudFacts& ours, std::uint32_t oursCarCount, std::span<std::uint8_t> ram, std::uint32_t player, std::vector<Difference>& out) {
  const std::uint32_t a = get32(ram, kRecordA + 4 * player), b = get32(ram, kRecordB + 4 * player);
  if (a == 0 || b == 0 || a + 0x60 > ram.size() || b + 0x40 > ram.size()) return;
  const auto check = [&](const std::string& name, std::int32_t mine, std::int32_t theirs) {
    if (mine != theirs && std::find(g_ignored.begin(), g_ignored.end(), name) == g_ignored.end()) out.push_back({"p" + std::to_string(player) + "." + name, mine, theirs});
  };
  const auto at = [&](std::uint32_t offset) { return static_cast<std::int32_t>(get32(ram, a + offset)); };
  check("manual", ours.manual, at(0));
  check("gear", ours.gear, at(4));
  check("place", ours.place, at(8));
  check("shownSpeed", ours.shownSpeed, at(0xC));
  check("revs", ours.revs, at(0x10));
  check("bestLap", ours.bestLap, at(0x20));
  check("total", ours.total, at(0x24));
  check("countdown", ours.countdown, at(0x28));
  for (std::uint32_t row = 0; row < view::kHudLapRows; ++row) check("lapRow" + std::to_string(row), ours.lapRows[row], at(0x2C + 4 * row));
  check("lapRowCount", ours.lapRowCount, static_cast<std::int32_t>(get32(ram, b + 0xC)));
  check("carCount", static_cast<std::int32_t>(oursCarCount), static_cast<std::int32_t>(get32(ram, b + 4)));
}

}  // namespace

int main(int argc, char** argv) {
  const char *tracePath = nullptr, *treePath = nullptr, *hudPath = nullptr, *expectPath = nullptr, *name = nullptr;
  unsigned show = 6;
  for (int i = 1; i < argc; ++i) {
    const auto more = [&] { return i + 1 < argc; };
    if (std::strcmp(argv[i], "--expect") == 0 && more()) expectPath = argv[++i];
    else if (std::strcmp(argv[i], "--name") == 0 && more()) name = argv[++i];
    else if (std::strcmp(argv[i], "--ignore") == 0 && more()) g_ignored.push_back(argv[++i]);
    else if (std::strcmp(argv[i], "--show") == 0 && more()) show = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (!tracePath) tracePath = argv[i];
    else if (!treePath) treePath = argv[i];
    else hudPath = argv[i];
  }
  if (hudPath == nullptr) {
    std::printf("usage: v1_hud_trace_lockstep <ticks.kotk> <tree.kotr> <hud ticks.kotk> [--expect <file> --name <recording>] [--show K]\n");
    return 2;
  }
  std::vector<std::uint8_t> traceBytes, treeBytes, hudBytes;
  if (!v1::readFileBytes(tracePath, traceBytes) || !v1::readFileBytes(treePath, treeBytes) || !v1::readFileBytes(hudPath, hudBytes)) {
    std::printf("SKIP: needs the three files\n");
    return 77;
  }
  auto image = std::make_unique<v1::TraceImage>(), hudImage = std::make_unique<v1::TraceImage>();
  if (const std::string why = image->open(traceBytes, treeBytes); !why.empty()) {
    std::printf("ERROR: %s\n", why.c_str());
    return 2;
  }
  if (const std::string why = hudImage->open(hudBytes, treeBytes); !why.empty()) {   // the HUD trace's ranges laid over the same base image
    std::printf("ERROR: the HUD trace: %s\n", why.c_str());
    return 2;
  }
  // The data the driver reads (the car body's manual word): the loader's from the disc, as `v1_trace_lockstep` does, or the base image's tables.
  std::vector<std::string> loaderErrors;
  std::unique_ptr<sim::SimData> imageData = v1::loadData(image->memory(), loaderErrors);
  const bool imageDataOk = loaderErrors.empty() && imageData;
  image->machine().withCall([&](v1::Call& call) {
    if (imageDataOk) v1::loadTables(call, *imageData);
  });
  const std::string where = v1::discFromEnvironment();
  std::unique_ptr<v1::DiscGame> disc;
  std::optional<kamata::core::Outcome<std::unique_ptr<sim::SimData>>> loaded;
  const sim::SimData* data = imageDataOk ? imageData.get() : nullptr;
  if (!where.empty()) {
    auto opened = v1::DiscGame::open(where);
    if (!opened.ok()) {
      std::printf("ERROR: %s\n", opened.error.c_str());
      return 2;
    }
    disc = std::move(opened.value);
    loaded.emplace(disc->raceData(v1::selectionOf(image->machine().ram())));
    if (!loaded->ok()) {
      std::printf("ERROR: the loader: %s\n", loaded->error.c_str());
      return 2;
    }
    data = loaded->value.get();
  }
  if (data == nullptr) {
    std::printf("SKIP: the base image's data does not load and no disc is named\n");
    return 77;
  }

  const std::array<host::CarAppearance, view::kMaxCars> appearance{};
  const host::CameraScales scales{0.46f};
  const auto classWord = static_cast<std::int32_t>(get32(image->machine().mutableRam(), 0x1DBFCEC));   // hub +0xC: the forced words are in the base image already
  // (no glow, scenery or draw data: the HUD trace compares the HUD alone)
  host::ViewAdapter adapter(host::ViewAdapterSetup{.appearance = appearance, .sceneCut = 1, .scales = scales, .hudKind = 0, .playerCars = {}, .billboard = {}, .glow = {}, .scenery = {}, .classWord = classWord, .choices = {}, .draw = nullptr});
  const auto frame = std::make_unique<view::FrameFacts>();

  std::uint64_t ticks = 0, exact = 0, differing = 0, serial = 0;
  std::string first = "-";
  std::map<std::string, std::uint64_t> byFact;
  unsigned shown = 0;
  while (image->next()) {
    if (!hudImage->next()) {
      std::printf("ERROR: the HUD trace is shorter than the recording's at tick %u\n", image->tick());
      return 2;
    }
    if (hudImage->tick() != image->tick()) {
      std::printf("ERROR: the HUD trace is not the same run: its tick %u against %u\n", hudImage->tick(), image->tick());
      return 2;
    }
    std::vector<std::string> errors;
    auto state = v1::loadState(image->memory(), errors);
    if (!state || !errors.empty()) continue;
    auto ram = image->machine().mutableRam();
    const bool raceExists = get32(ram, kPlayerList) != 0 && get32(ram, kGameMode) != 0 && state->race.gameMode > 0;
    if (!raceExists || state->race.playerCount < 1 || sim::inFlyover(state->race)) continue;
    sim::Events events;
    auto hudState = std::make_unique<sim::SimState>(*state);
    try {
      SilentSigns noVoices;
      sim::stepHud(*hudState, *data, events, noVoices);
      auto afterViewSide = std::make_unique<sim::ViewRun>();   // only the cars' draw frames, which the adapter reads; every tick is a new one
      afterViewSide->carFrames = sim::carDrawFrames(*state, *data, serial++);
      const kamata::core::Status made = adapter.update(*state, *afterViewSide, events, *frame);
      if (!made.ok()) continue;
    } catch (const sim::SimFault&) {
      continue;
    }
    ++ticks;
    std::vector<Difference> found;
    auto hudRam = hudImage->machine().mutableRam();
    for (std::uint32_t offset = 0; offset < 0x10; offset += 4) {   // the HUD trace is the same run: car 0's position words equal the recording's
      if (get32(hudRam, kCarZeroPosition + offset) != get32(ram, kCarZeroPosition + offset)) {
        std::printf("ERROR: the HUD trace is not the same game: car 0's position differs at tick %u\n", image->tick());
        return 2;
      }
    }
    const std::uint32_t players = state->race.playerCount;
    for (std::uint32_t p = 0; p < players && p < frame->viewCount; ++p) compare(frame->views[p].hud, static_cast<std::uint32_t>(frame->views[p].carCount), hudRam, p, found);
    if (found.empty()) {
      ++exact;
      continue;
    }
    ++differing;
    if (first == "-") first = std::to_string(image->tick()) + ":" + found.front().fact;
    for (const Difference& d : found) ++byFact[d.fact];
    if (shown++ < show) {
      for (const Difference& d : found) std::printf("tick %u: %s ours %d theirs %d\n", image->tick(), d.fact.c_str(), d.ours, d.theirs);
    }
  }
  if (!image->error().empty() || !hudImage->error().empty()) {
    std::printf("ERROR: %s%s\n", image->error().c_str(), hudImage->error().c_str());
    return 2;
  }
  char line[256];
  std::snprintf(line, sizeof line, "%s ticks=%llu exact=%llu differing=%llu first=%s", name != nullptr ? name : "run", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(exact),
                static_cast<unsigned long long>(differing), first.c_str());
  std::printf("%s\n", line);
  for (const auto& [fact, count] : byFact) std::printf("    %-20s %llu ticks\n", fact.c_str(), static_cast<unsigned long long>(count));
  if (expectPath != nullptr && name != nullptr) {
    std::ifstream in(expectPath);
    std::string text;
    bool found = false, same = false;
    while (std::getline(in, text)) {
      if (text.empty() || text[0] == '#' || text.rfind(std::string(name) + " ", 0) != 0) continue;
      found = true;
      same = text == line;
    }
    if (!found) {
      std::printf("FAIL: no expectation for %s in %s\n", name, expectPath);
      return 1;
    }
    if (!same) std::printf("FAIL: the run is not the stored line\n");
    return same ? 0 : 1;
  }
  return differing == 0 && ticks != 0 ? 0 : 1;
}
