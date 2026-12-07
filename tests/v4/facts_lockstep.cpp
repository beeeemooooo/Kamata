// V4 (K3 plan 1, 3A): the `ViewFacts` of every tick of a recorded race, from the oracle's state, against the facts the oracle's own words make. Per tick t of the oracle's stock trace:
// the whole state is loaded from the oracle's image at the end of t (`v1::loadState`), the camera's previous record is the oracle's camera at the end of t - 1, `sim::stepView` makes
// the camera and the selection, `sim::stepHud` the HUD's calls, and the real adapter turns them into facts ("ours"). "Theirs" is the same adapter over the oracle's camera words and the
// oracle's block list, fog words and HUD record words (the cars' facts are the state's in both, so they cancel; `view_adapter_unit` and `view_adapter_disc` show that the adapter itself
// turns records into facts rightly). Compared member by member with names, floats bit for bit (the V1 allowance is not needed at one step from the oracle's state):
//   camera: pose (16 words), vertical and horizontal field of view, near, far, mode        [viewed ticks: the race's own view, from the camera's first tick]
//   course: block count, every block number and its detail
//   fog:    near, far, colour, rampStart (both sides run the same adapter, so the ramp start proves the inputs agree: the words and the camera's focal length, not the formula; that is `select_unit`)
//   HUD:    manual, gear, place, shown speed, revs, best lap, total time, countdown, the lap rows (record A's words at *(0x335020)): the counters the facts carry
// The time words carry the original's random low digit (the plan's Reversal excludes it): the lockstep compares a time as is (it is exact), and the free lane also reports the HUD with a time
// within 16 ms of the oracle's taken as equal (the named mask).
// Not here, with the test that covers each: the cars' level of detail and visibility (V0: `cull_v0`; lockstep against Fukami's scene capture: `cull_lockstep_race`, ticks 3,607 to 5,865
// only), the cars' light and tint (`select_lockstep`: the tint of every lit car and the last car's two matrices), the cars' matrices and wheels (`SimState`, exact by V1), the intro's camera
// (K6), and the demo's camera and selection (the replay camera, K6: the demo is compared for the HUD only).
//
//   v4_facts_lockstep <ticks.kotk> <replay.krpl> [--hud-trace <hud ticks.kotk>] [--no-free] [--first-tick N] [--ticks N] [--show K]
//   The HUD's records live at 0x100000 and are in no range of the general trace: `--hud-trace` is a second run of the oracle (ranges 0x335020 and 0x100000..0x102000, the same stock
//   settings, so the same ticks) read in step; without it the HUD is not compared.      (the disc: KAMATA_DISC_CHD or KAMATA_DISC_FOLDER)
//   exit 0 every compared fact of every compared tick equal, 1 a fact differs, 2 an error, 77 skipped
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "camera_memory.h"
#include "disc_race_data.h"
#include "host/replay_input.h"
#include "host/view_adapter.h"
#include "read_file.h"
#include "select_memory.h"
#include "sim/car_draw_frames.h"
#include "sim/hud_driver.h"
#include "sim/race_run.h"
#include "sim/setup.h"
#include "sim_image.h"
#include "trace_image.h"

namespace {

namespace cm = kamata::v4::camera_memory;
namespace sm = kamata::v4::select_memory;
namespace sim = kamata::sim;
namespace view = kamata::view;
namespace host = kamata::host;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kHudRecordA = 0x335020;   // *(0x335020 + 4 p): the player's record A (docs/behaviour/hud.md 2)

std::uint32_t bits(float f) {
  std::uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// The HUD driver's callee when the sound is not compared.
struct SilentSigns {
  void startSignVoice(std::int32_t) {}
};

struct Tally {
  std::uint64_t compared = 0, exact = 0, firstDifferent = 0;
  std::uint64_t nibbleOnly = 0;   // ticks of the HUD times that differ only within the random digit of a time
};

// One named comparison of a tick: which facts differ.
struct Tick {
  std::vector<std::string> camera, course, fog, hud, cars;
  bool nibbleOnly = false;
};

void word(std::vector<std::string>& out, const char* name, std::uint32_t ours, std::uint32_t theirs) {
  if (ours == theirs) return;
  char text[96];
  std::snprintf(text, sizeof text, "%s ours %08x theirs %08x", name, ours, theirs);
  out.push_back(text);
}

void number(std::vector<std::string>& out, const char* name, std::int32_t ours, std::int32_t theirs) {
  if (ours == theirs) return;
  char text[96];
  std::snprintf(text, sizeof text, "%s ours %d theirs %d", name, ours, theirs);
  out.push_back(text);
}

void compareCamera(const view::CameraFacts& a, const view::CameraFacts& b, std::vector<std::string>& out) {
  for (int row = 0; row < 4; ++row) {
    const kamata::core::Vec4& x = a.pose.row[row];
    const kamata::core::Vec4& y = b.pose.row[row];
    const std::string base = "camera.pose.row" + std::to_string(row);
    word(out, (base + ".x").c_str(), bits(x.x), bits(y.x));
    word(out, (base + ".y").c_str(), bits(x.y), bits(y.y));
    word(out, (base + ".z").c_str(), bits(x.z), bits(y.z));
    word(out, (base + ".w").c_str(), bits(x.w), bits(y.w));
  }
  word(out, "camera.verticalFieldOfView", bits(a.verticalFieldOfView), bits(b.verticalFieldOfView));
  word(out, "camera.horizontalFieldOfView", bits(a.horizontalFieldOfView), bits(b.horizontalFieldOfView));
  word(out, "camera.nearDistance", bits(a.nearDistance), bits(b.nearDistance));
  word(out, "camera.farDistance", bits(a.farDistance), bits(b.farDistance));
  number(out, "camera.mode", a.mode, b.mode);
}

void compareCourse(const view::CourseFacts& a, const view::CourseFacts& b, std::vector<std::string>& out) {
  number(out, "course.blockCount", a.blockCount, b.blockCount);
  const std::size_t n = a.blockCount < b.blockCount ? a.blockCount : b.blockCount;
  for (std::size_t i = 0; i < n; ++i) {
    if (a.blocks[i].block != b.blocks[i].block || a.blocks[i].detail != b.blocks[i].detail) {
      out.push_back("course.blocks[" + std::to_string(i) + "] ours " + std::to_string(a.blocks[i].block) + "/" + std::to_string(a.blocks[i].detail) + " theirs " + std::to_string(b.blocks[i].block) + "/" +
                    std::to_string(b.blocks[i].detail));
      return;   // the first block that differs names the list
    }
  }
}

void compareFog(const view::FogFacts& a, const view::FogFacts& b, std::vector<std::string>& out) {
  word(out, "fog.nearDistance", bits(a.nearDistance), bits(b.nearDistance));
  word(out, "fog.farDistance", bits(a.farDistance), bits(b.farDistance));
  word(out, "fog.rampStart", bits(a.rampStart), bits(b.rampStart));
  word(out, "fog.colour.red", bits(a.colour.red), bits(b.colour.red));
  word(out, "fog.colour.green", bits(a.colour.green), bits(b.colour.green));
  word(out, "fog.colour.blue", bits(a.colour.blue), bits(b.colour.blue));
}

// The cars' facts (the free lane only: in the lockstep both adapters hold the oracle's state, so they cancel): each car's pose and each wheel's anchor, spin, step and steer, bit for bit.
// Two floats are the same here when their bits are, or both are below 1e-30 in magnitude (the original flushes denormals, the plain float does not: register D28, as v1_trace_compare).
bool sameFloat(float a, float b) {
  constexpr float kSmallest = 1e-30f;
  return bits(a) == bits(b) || ((a > -kSmallest && a < kSmallest) && (b > -kSmallest && b < kSmallest));
}

void compareCars(const view::ViewFacts& a, const view::ViewFacts& b, std::vector<std::string>& out, float& largestPositionStep) {
  largestPositionStep = 0.0f;
  for (std::size_t c = 0; c < a.carCount && c < b.carCount; ++c) {
    const std::string car = "car[" + std::to_string(c) + "].";
    bool pose = false;
    for (int row = 0; row < 4; ++row) {
      const float* x = &a.cars[c].pose.row[row].x;
      const float* y = &b.cars[c].pose.row[row].x;
      for (int lane = 0; lane < 4; ++lane) pose = pose || !sameFloat(x[lane], y[lane]);
    }
    if (pose) out.push_back(car + "pose differs");
    for (int lane = 0; lane < 3; ++lane) {
      const float* x = &a.cars[c].pose.row[3].x;
      const float* y = &b.cars[c].pose.row[3].x;
      const float apart = x[lane] > y[lane] ? x[lane] - y[lane] : y[lane] - x[lane];
      if (apart > largestPositionStep) largestPositionStep = apart;
    }
    for (std::size_t w = 0; w < view::kWheelsPerCar; ++w) {
      const view::WheelFacts& x = a.cars[c].wheels[w];
      const view::WheelFacts& y = b.cars[c].wheels[w];
      const std::string wheel = car + "wheel[" + std::to_string(w) + "].";
      if (!sameFloat(x.anchor.x, y.anchor.x) || !sameFloat(x.anchor.y, y.anchor.y) || !sameFloat(x.anchor.z, y.anchor.z)) out.push_back(wheel + "anchor differs");
      if (!sameFloat(x.spin, y.spin)) out.push_back(wheel + "spin differs");
      if (!sameFloat(x.spinStep, y.spinStep)) out.push_back(wheel + "spinStep differs");
      if (!sameFloat(x.yaw, y.yaw)) out.push_back(wheel + "yaw differs");
      if (!sameFloat(x.camber, y.camber)) out.push_back(wheel + "camber differs");
    }
    if (std::memcmp(a.cars[c].tableColours.data(), b.cars[c].tableColours.data(), sizeof a.cars[c].tableColours) != 0) out.push_back(car + "table colours differ");
  }
}

// The HUD facts against record A's words.
template <class Memory>
void compareHud(const view::HudFacts& ours, const Memory& m, std::vector<std::string>& out, bool& nibbleOnly) {
  const std::uint32_t record = m.read32(kHudRecordA);
  const auto at = [&](std::uint32_t offset) { return static_cast<std::int32_t>(m.read32(record + offset)); };
  number(out, "hud.manual", ours.manual, at(0));
  number(out, "hud.gear", ours.gear, at(4));
  number(out, "hud.place", ours.place, at(8));
  number(out, "hud.shownSpeed", ours.shownSpeed, at(0xC));
  number(out, "hud.revs", ours.revs, at(0x10));
  std::vector<std::string> times;
  number(times, "hud.bestLap", ours.bestLap, at(0x20));
  number(times, "hud.total", ours.total, at(0x24));
  number(times, "hud.countdown", ours.countdown, at(0x28));
  for (int row = 0; row < view::kHudLapRows; ++row) {
    const std::string name = "hud.lapRows[" + std::to_string(row) + "]";
    number(times, name.c_str(), ours.lapRows[static_cast<std::size_t>(row)], at(0x2C + 4 * static_cast<std::uint32_t>(row)));
  }
  // A time that differs by less than 16 ms is the random low nibble the plan leaves out (named mask: |ours - theirs| < 16 for every time word).
  bool onlyNibble = !times.empty();
  const std::int32_t mine[] = {ours.bestLap, ours.total, ours.countdown, ours.lapRows[0], ours.lapRows[1], ours.lapRows[2], ours.lapRows[3], ours.lapRows[4]};
  const std::uint32_t offsets[] = {0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C};
  for (int i = 0; i < 8; ++i) {
    const std::int32_t theirs = at(offsets[i]);
    if (mine[i] != theirs && (mine[i] - theirs >= 16 || theirs - mine[i] >= 16)) onlyNibble = false;   // the random digit moves a time by less than 16 ms
  }
  if (onlyNibble) nibbleOnly = true;
  out.insert(out.end(), times.begin(), times.end());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: v4_facts_lockstep <ticks.kotk> <replay.krpl> [--first-tick N] [--ticks N] [--show K]\n");
    return 2;
  }
  std::uint32_t firstTick = 0;
  std::uint64_t maxTicks = UINT64_MAX;
  unsigned show = 8;
  const char* hudTracePath = nullptr;
  bool noFree = false;
  for (int i = 3; i < argc; ++i) {
    if (std::strcmp(argv[i], "--no-free") == 0) noFree = true;
    if (std::strcmp(argv[i], "--hud-trace") == 0) hudTracePath = argv[i + 1];
    if (std::strcmp(argv[i], "--first-tick") == 0) firstTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--ticks") == 0) maxTicks = std::strtoull(argv[i + 1], nullptr, 10);
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  std::vector<std::uint8_t> replayBytes;
  const std::string where = kamata::v1::discFromEnvironment();
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe || !kamata::v1::readFileBytes(argv[2], replayBytes) || where.empty()) {
      std::printf("SKIP: needs the trace, the replay and KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
      return kExitSkip;
    }
  }
  const auto replay = host::openPadDriverReplay(replayBytes);
  if (!replay.ok()) {
    std::printf("ERROR: the replay: %s\n", replay.error.c_str());
    return 2;
  }
  auto disc = kamata::v1::DiscGame::open(where);
  if (!disc.ok()) {
    std::printf("ERROR: %s\n", disc.error.c_str());
    return 2;
  }
  const auto selection = replay.value.start.selection;
  auto data = disc.value->raceData(selection);
  auto viewData = disc.value->viewData(selection);
  if (!data.ok() || !viewData.ok()) {
    std::printf("ERROR: the loader: %s\n", (!data.ok() ? data.error : viewData.error).c_str());
    return 2;
  }
  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }

  kamata::v4::TraceImage hudTrace;
  if (hudTracePath != nullptr && !hudTrace.open(hudTracePath, error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }
  const host::CameraScales scales{viewData.value.camera.projectionYScale};
  const std::array<host::CarAppearance, view::kMaxCars> appearance{};
  // (the lockstep compares the facts the oracle's words give: no glow, scenery or draw data, the game's choices)
  const host::ViewAdapterSetup setup{.appearance = appearance, .sceneCut = 1, .scales = scales, .hudKind = 0, .playerCars = {}, .billboard = {}, .glow = {}, .scenery = {}, .classWord = 0, .choices = {}, .draw = nullptr};
  host::ViewAdapter oursAdapter(setup), theirsAdapter(setup);
  sim::ViewRun run;
  sim::CameraState previousCamera;   // the oracle's camera at the end of the tick before
  // The free lane: the race run from `sim::setup` and the replay alone (what `kamata --race` does), its facts against the same words, so that the first tick a fact differs at is measured
  // (the plan's gate number). Its state leaves the oracle's after the float rule's first event (tick 4,673 for the cars), so a divergence before that is a finding.
  const host::RaceStart& start = replay.value.start;
  host::ViewAdapter freeAdapter(setup);
  auto freeState = std::make_unique<sim::SimState>();
  sim::ViewRun freeRun;
  sim::Events freeEvents;
  std::size_t freeRecord = 0;
  bool freeAlive = !noFree;
  view::ViewFacts freeFacts;
  const auto freeFrame = std::make_unique<view::FrameFacts>(), oursFrame = std::make_unique<view::FrameFacts>(), theirsFrame = std::make_unique<view::FrameFacts>();   // on the heap: a frame is some 187 KB
  bool freeFresh = false;
  sim::Events setUpEvents;   // the set-up's sound requests: the facts compared are the picture's
  if (freeAlive) sim::setup(*freeState, *data.value, start.config, start.seed, setUpEvents);
  Tally freeCars, freeCamera, freeCourse, freeFog, freeHud, freeHudMasked;   // the last: the time words within 16 ms of the oracle's (the random digit the plan leaves out)
  std::map<std::string, std::uint64_t> freeFirst;   // per fact, the first counter it differed at
  std::string freeRefusal;
  std::uint64_t freeCarsIndex = 0;
  std::uint64_t freeCarsMillimetre = 0;   // the first counter at which a car's position is more than 1 mm from the oracle's
  unsigned freeShown = 0;
  std::uint64_t ticks = 0, compareTicks = 0, viewedTicks = 0, loadErrors = 0, refused = 0;
  std::map<std::string, std::uint64_t> byFact;
  std::uint64_t exactTicks = 0, firstDifferent = 0;
  Tally camera, course, fog, hud;
  unsigned shown = 0;
  std::uint32_t counter = 0, firstCounter = 0, lastCounter = 0;
  while (trace.next(counter)) {
    ++ticks;
    freeFresh = false;
    if (freeAlive && ticks - 1 >= start.frameWordStart && freeRecord < replay.value.replay.tickCount()) {
      const auto input = host::tickInputOf(replay.value, freeRecord);
      if (!input.ok()) {
        std::printf("ERROR: %s\n", input.error.c_str());
        return 2;
      }
      freeEvents.clear();
      try {
        sim::stepViewedRaceTick(*freeState, *data.value, viewData.value, freeRun, replay.value.setups, input.value, freeEvents);
        const kamata::core::Status made = freeAdapter.update(*freeState, freeRun, freeEvents, *freeFrame);
        if (made.ok()) {
          freeFacts = freeFrame->views[0];
          freeFresh = freeRecord >= 1;   // record 0 is the tick before the trace's first compared one (as v1_trace_compare)
        }
      } catch (const sim::SimFault& fault) {
        freeAlive = false;
        freeRefusal = "the free run's record " + std::to_string(freeRecord) + ": " + fault.what();
      }
      ++freeRecord;
    }
    if (hudTracePath != nullptr) {
      std::uint32_t hudCounter = 0;
      if (!hudTrace.next(hudCounter) || hudCounter != counter) {
        std::printf("ERROR: the HUD trace is not the same run: its tick %u against %u\n", hudCounter, counter);
        return 2;
      }
    }
    const bool raceExists = trace.read32(sm::kPlayerList) != 0 && trace.read32(sm::kGameMode) != 0;   // a player and the race running: before it (the intro, the menu) and in the demo (no player) there is no HUD to compare
    const sim::CameraState oracleCamera = cm::readState(trace);
    const std::uint32_t car = trace.read32(cm::kAllCars);
    const bool wasPosed = previousCamera.posed;
    const sim::CameraState before = previousCamera;
    previousCamera = oracleCamera;
    previousCamera.posed = trace.read32(sm::kGameMode) != 0;
    if (!raceExists || counter < firstTick || compareTicks >= maxTicks) continue;
    std::vector<std::string> loadProblems;
    auto state = kamata::v1::loadState({trace.ram(), trace.scratchpad()}, loadProblems);
    loadErrors += loadProblems.size();
    const bool viewed = sim::isViewed(*state) && car != 0 && trace.read32(sm::kGameMode) != 0;
    // Ours: the camera and selection from the camera of the tick before, the HUD's calls from the state.
    sim::Events events;
    std::unique_ptr<sim::SimState> hudState = std::make_unique<sim::SimState>(*state);
    try {
      SilentSigns noVoices;   // the sound is not what this run compares
      sim::stepHud(*hudState, *data.value, events, noVoices);
      run.carFrames = sim::carDrawFrames(*state, *data.value, run.carFrames.serial);   // the tick's draw frames, once, as the race's tick entry makes them
      if (viewed) {
        run.camera = before;
        run.camera.posed = wasPosed;
        run.selection = {};
        sim::stepView(*state, *data.value, viewData.value, run, std::nullopt);   // only race ticks (the flyover has no HUD to compare): no clock step is needed
      }
    } catch (const sim::SimFault& fault) {
      ++refused;
      if (shown < show) std::printf("tick %u: refused: %s\n", counter, fault.what());
      continue;
    }
    sim::CameraState oursCamera = viewed ? run.camera : sim::CameraState{};
    sim::DrawSelection oursSelection = viewed ? run.selection : sim::DrawSelection{};
    // Theirs: the oracle's camera words, block list and fog words.
    sim::CameraState theirsCamera = viewed ? oracleCamera : sim::CameraState{};
    theirsCamera.posed = viewed;
    theirsCamera.cut = oursCamera.cut;
    sim::DrawSelection theirsSelection = oursSelection;
    if (viewed) {
      sim::VisibleBlocks& b = theirsSelection.blocks;
      b = {};
      b.count = trace.read32(sm::kVisibleCount);
      b.nearCount = trace.read32(sm::kVisibleNear);
      for (std::uint32_t i = 0; i < b.count && i < sim::kMaxVisibleBlocks; ++i) b.blocks[i] = static_cast<std::uint16_t>(trace.read32(sm::kVisibleBlocks + 4 * i));
      theirsSelection.fog.nearWord = static_cast<std::int32_t>(trace.read32(sm::kFogNear));
      theirsSelection.fog.farWord = static_cast<std::int32_t>(trace.read32(sm::kFogFar));
      for (std::uint32_t lane = 0; lane < 4; ++lane) theirsSelection.fog.colour[lane] = static_cast<std::int32_t>(trace.read32(sm::kFogColour + 4 * lane));
    }
    // Only the camera and the selection differ between the two runs (ours, and the oracle's words); the start signal is the same one in both (`run.signal`, ours), so it is not compared here: the oracle's counter is
    // compared in `v1_trace_lockstep_replay`, and the animated props' choice it drives in `host_race_pause_oracle` and the facts pins. Every other member stays at its default (named, since `ViewRun` no longer starts with the camera).
    sim::ViewRun oursRun;
    oursRun.camera = oursCamera;
    oursRun.selection = oursSelection;
    oursRun.signal = run.signal;
    oursRun.carFrames = run.carFrames;
    sim::ViewRun theirsRun;
    theirsRun.camera = theirsCamera;
    theirsRun.selection = theirsSelection;
    theirsRun.signal = run.signal;
    theirsRun.carFrames = run.carFrames;
    const kamata::core::Status ours = oursAdapter.update(*state, oursRun, events, *oursFrame);
    const kamata::core::Status theirs = theirsAdapter.update(*state, theirsRun, events, *theirsFrame);
    if (!ours.ok() || !theirs.ok()) {
      ++refused;
      continue;
    }
    ++compareTicks;
    if (compareTicks == 1) firstCounter = counter;
    lastCounter = counter;
    Tick tick;
    if (viewed) {
      ++viewedTicks;
      compareCamera(oursFrame->views[0].camera, theirsFrame->views[0].camera, tick.camera);
      compareCourse(oursFrame->views[0].course, theirsFrame->views[0].course, tick.course);
      compareFog(oursFrame->views[0].fog, theirsFrame->views[0].fog, tick.fog);
    }
    if (hudTracePath != nullptr) compareHud(oursFrame->views[0].hud, hudTrace, tick.hud, tick.nibbleOnly);
    const auto score = [&](Tally& t, const std::vector<std::string>& differences, bool counts) {
      if (!counts) return;
      ++t.compared;
      if (differences.empty()) ++t.exact;
      else {
        if (t.firstDifferent == 0) t.firstDifferent = counter;
        for (const std::string& d : differences) ++byFact[d.substr(0, d.find(' '))];
      }
    };
    score(camera, tick.camera, viewed);
    score(course, tick.course, viewed);
    score(fog, tick.fog, viewed);
    score(hud, tick.hud, hudTracePath != nullptr);
    if (tick.nibbleOnly && !tick.hud.empty()) ++hud.nibbleOnly;
    if (freeFresh && viewed) {
      Tick freeTick;
      float positionStep = 0.0f;
      compareCars(freeFacts, theirsFrame->views[0], freeTick.cars, positionStep);
      if (positionStep > 0.001f && freeCarsMillimetre == 0) {
        freeCarsMillimetre = counter;
        freeCarsIndex = ticks - 1;
      }
      compareCamera(freeFacts.camera, theirsFrame->views[0].camera, freeTick.camera);
      compareCourse(freeFacts.course, theirsFrame->views[0].course, freeTick.course);
      compareFog(freeFacts.fog, theirsFrame->views[0].fog, freeTick.fog);
      if (hudTracePath != nullptr) compareHud(freeFacts.hud, hudTrace, freeTick.hud, freeTick.nibbleOnly);
      const auto freeScore = [&](Tally& t, const std::vector<std::string>& differences) {
        ++t.compared;
        if (differences.empty()) ++t.exact;
        else if (t.firstDifferent == 0) t.firstDifferent = counter;
        for (const std::string& d : differences)
          if (freeFirst.emplace(d.substr(0, d.find(' ')), counter).second && freeShown < show) {
            ++freeShown;
            std::printf("free lane, counter %u: %s\n", counter, d.c_str());
          }
      };
      freeScore(freeCars, freeTick.cars);
      freeScore(freeCamera, freeTick.camera);
      freeScore(freeCourse, freeTick.course);
      freeScore(freeFog, freeTick.fog);
      if (hudTracePath != nullptr) {
        freeScore(freeHud, freeTick.hud);
        std::vector<std::string> masked;
        for (const std::string& d : freeTick.hud) {
          const bool isTime = d.rfind("hud.bestLap", 0) == 0 || d.rfind("hud.total", 0) == 0 || d.rfind("hud.countdown", 0) == 0 || d.rfind("hud.lapRows", 0) == 0;
          if (!(isTime && freeTick.nibbleOnly)) masked.push_back(d);
        }
        ++freeHudMasked.compared;
        if (masked.empty()) ++freeHudMasked.exact;
        else if (freeHudMasked.firstDifferent == 0) {
          freeHudMasked.firstDifferent = counter;
          std::printf("free lane, first hud difference beyond the random digit, counter %u: %s\n", counter, masked[0].c_str());
        }
      }
    }
    const bool same = tick.camera.empty() && tick.course.empty() && tick.fog.empty() && tick.hud.empty();
    if (same) ++exactTicks;
    else {
      if (firstDifferent == 0) firstDifferent = counter;
      if (shown < show) {
        ++shown;
        for (const auto* list : {&tick.camera, &tick.course, &tick.fog, &tick.hud})
          for (std::size_t i = 0; i < list->size() && i < 4; ++i) std::printf("tick %u: %s\n", counter, (*list)[i].c_str());
      }
    }
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  const auto line = [](const char* name, const Tally& t) {
    std::printf("  %-31s %llu of %llu ticks exact", name, static_cast<unsigned long long>(t.exact), static_cast<unsigned long long>(t.compared));
    if (t.firstDifferent != 0) std::printf(" (first difference at counter %llu)", static_cast<unsigned long long>(t.firstDifferent));
    std::printf("\n");
  };
  std::printf("V4 facts lockstep: %llu ticks in the trace (trace hash %016llx), %llu compared (counters %u to %u), %llu with the race's own view, %llu refused, %llu load notes\n", static_cast<unsigned long long>(ticks),
              static_cast<unsigned long long>(trace.traceHash()), static_cast<unsigned long long>(compareTicks), firstCounter, lastCounter, static_cast<unsigned long long>(viewedTicks),
              static_cast<unsigned long long>(refused), static_cast<unsigned long long>(loadErrors));
  line("camera", camera);
  line("course", course);
  line("fog", fog);
  line("hud", hud);
  std::printf("  hud ticks that differ only within the random digit of a time: %llu\n", static_cast<unsigned long long>(hud.nibbleOnly));
  for (const auto& [name, count] : byFact) std::printf("    %-34s %llu ticks\n", name.c_str(), static_cast<unsigned long long>(count));
  std::printf("  %llu of %llu ticks equal in every fact\n", static_cast<unsigned long long>(exactTicks), static_cast<unsigned long long>(compareTicks));
  if (!noFree) {
    std::printf("free lane (setup and the replay, no oracle input; %zu records run%s%s): facts against the oracle's words\n", freeRecord, freeRefusal.empty() ? "" : "; REFUSED: ", freeRefusal.c_str());
    line("cars", freeCars);
    std::printf("  a car's position first differs by more than 1 mm at counter %llu (trace index %llu)\n", static_cast<unsigned long long>(freeCarsMillimetre), static_cast<unsigned long long>(freeCarsIndex));
    line("camera", freeCamera);
    line("course", freeCourse);
    line("fog", freeFog);
    line("hud", freeHud);
    line("hud, times within the random digit (< 16 ms)", freeHudMasked);
    std::vector<std::pair<std::uint64_t, std::string>> order;
    for (const auto& [name, at] : freeFirst) order.emplace_back(at, name);
    std::sort(order.begin(), order.end());
    for (std::size_t i = 0; i < order.size() && i < 12; ++i) std::printf("    first %-34s at counter %llu\n", order[i].second.c_str(), static_cast<unsigned long long>(order[i].first));
  }
  return exactTicks == compareTicks && compareTicks != 0 ? 0 : 1;   // the free lane is a measurement: it does not set the exit code
}
