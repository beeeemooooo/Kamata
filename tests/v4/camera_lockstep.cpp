// The race camera in lockstep with the oracle (K3 plan 3A, V4's first row): the camera's state is set from the oracle's end of tick t - 1, the camera's stage takes the tick's
// inputs from the end of tick t (the car, the race's words and the pad's two bytes: the original runs the camera after the update tree in the same tick), one step, and the
// result is compared with the oracle's camera block at the end of tick t, at the stock settings (ratio 4:3, car_lod 1, draw_distance 0). The trace is the oracle's delta trace
// (docs/formats/ORACLE_TRACE.md) of a run with RRV_ORACLE_RANGES holding the tree-written ranges and the view ranges and the cars' first vectors and footprints (the file that
// made it is `local` to the oracle checkout: `rrv-oracle/local/oracle-out/view-ranges-cam.txt`). The constants are read from the user's own executable.
//
//   camera_lockstep <ticks.kotk> <disc folder or CHD> [--first-tick N] [--last-tick N] [--show K] [--poke T:ADDR:VALUE]... [--stale-lane HEX] [--leftover zero|prev] [--skip-mode N] [--expect-skipped N] [--expect-shake N] [--expect file]
//   exit 0 when every compared tick is exact, 1 when one differs, 2 on an error, 77 skipped
//
// The race camera's modes 1 to 3 (K6 M3d, recording k6-camview): the stage also takes the view's `RaceCameraModeState` (the chase filter and mode 2's height word, from the oracle's end of t - 1) and, while the
// mode word is 1, the course from the disc (the same race data the flyover uses); the filter's four words and the height word are compared with the camera block. `--poke T:ADDR:VALUE` (hex, the oracle's own syntax)
// sets the state tick T + 1 starts from: the mode word and the view-changed word, which the oracle's pokes wrote at the end of tick T.
// Two inputs the trace cannot give, both measured:
//   --stale-lane HEX: the word at sp + 0x2C of 0x200518's stack frame, which the chase filter's vector add takes as its fourth lane (the filter's fourth word, the camera angles' w lane and the listener direction's w).
//       The stack is not traced. [observed: k6-camview] it is the constant 0x01DBEF90 (a hub address, read as a float) in all 600 chase ticks: the oracle's fourth word grows by it each tick. The run FAILS when the word
//       the oracle's fourth lane implies is not exactly the fed one in any chase tick whose filter step ran (its previous value plus the fed word, in float, is its new value), and says at the end which words and how many ticks would differ with the simulation's own 0.
//   --leftover zero|prev: the frame record's old words at the camera's entry (0x20B4F8 reads them): zero (the simulation's), or the previous tick's end record (a data point only: wrong in principle, the record at
//       the end of a tick is overwritten by what runs after the camera).
//   --skip-mode N: the ticks whose mode word is N are not compared (mode 4: the library's double arctangent is the oracle's host atan2, see the commit). --expect-skipped N: the run fails unless exactly N ticks were skipped.
//   --expect FILE: lines "<tick> <word>" the port is known to differ in; a difference not listed fails, a listed one not seen fails.
//
// The flyover's ticks (gameMode 0) are compared too, when the trace holds the race's words and the cars (`fs-race-stock`, `fs-r4-stock`): the camera stage of the flyover (`stepIntroCameraStage`) takes the
// oracle's clock counter of the end of t - 1 (the counter the tick posed from), the car's position and the camera path and course from the user's disc, and its words are compared with the oracle's
// camera block, projection and the node the camera function keeps (0x1D691B8), bit for bit. The listener is not compared there: its flyover branch (0x2169E0) is K4's.
//
// What is compared (bit for bit, `docs/behaviour/view.md` 9): the mode, the view-changed, look-back and look-back-pose words, the focal length, the near and far planes, the pose's
// angles and eye (all four lanes each), the world-to-view matrix, and the listener's pose (its flag and node are the sparks' spot, proved by v4_trails_lockstep). Not compared: the view-to-screen and the world-to-screen matrices (the graphics chip's
// screen scale and offset, plan 3.8) and the camera block's constant words (set at boot).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "camera_memory.h"
#include "camera_words.h"
#include "core/hash.h"
#include "core/library_random.h"
#include "trace_image.h"
#include "disc_race_data.h"
#include "load/camera_constants_load.h"
#include "load/disc_game.h"
#include "sim/camera_stage.h"
#include "sim/camera_step.h"
#include "sim/intro_camera_step.h"
#include "sim/sim_fault.h"

namespace {

namespace cm = kamata::v4::camera_memory;
using kamata::v4::bitsOf;
using kamata::v4::Compared;
using kamata::v4::compared;

constexpr int kExitSkip = 77;

// A poke of the oracle's run (RRV_ORACLE_POKE T:ADDR:VALUE, hex): written at the end of tick T, after its record, so it is the state tick T + 1 starts from. The words the camera's records hold are the
// only ones taken (the mode, view-changed and look-back words); any other address is an error, not a silent no-op.
struct Poke {
  std::uint32_t tick = 0, address = 0, value = 0;
};

// One run of ticks with the same mode word (the oracle's, at the end of the tick).
struct Stretch {
  std::int32_t mode = 0;
  std::uint32_t first = 0, last = 0;
  std::uint64_t ticks = 0, exact = 0, expected = 0, different = 0, refused = 0;
  std::uint32_t firstDifferent = 0;
  std::string firstWord;
};

bool parsePoke(const char* text, Poke& poke) {
  char* end = nullptr;
  const unsigned long tick = std::strtoul(text, &end, 10);
  if (end == text || *end != ':') return false;
  const char* addressText = end + 1;
  const unsigned long address = std::strtoul(addressText, &end, 16);
  if (end == addressText || *end != ':') return false;
  const char* valueText = end + 1;
  const unsigned long value = std::strtoul(valueText, &end, 16);
  if (end == valueText || *end != '\0') return false;
  poke = {static_cast<std::uint32_t>(tick), static_cast<std::uint32_t>(address), static_cast<std::uint32_t>(value)};
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  namespace assets = kamata::assets;
  namespace load = kamata::load;
  if (argc < 3) {
    std::printf(
        "usage: camera_lockstep <ticks.kotk> <disc folder or CHD> [--first-tick N] [--last-tick N] [--show K] [--poke T:ADDR:VALUE]... [--stale-lane HEX] [--leftover zero|prev] [--skip-mode N] [--expect-skipped N] [--expect file]\n");
    return 2;
  }
  std::uint32_t firstTick = 0;
  unsigned show = 5;
  std::uint32_t lastTick = 0xFFFFFFFFu;
  bool leftoverFromPrevious = false;   // --leftover prev: the frame record's old words are the previous tick's end record (a data point; the default, zero, is the simulation's)
  std::vector<Poke> pokes;
  std::set<std::pair<std::uint32_t, std::string>> expectedDifferences;   // --expect <file>: lines "<tick> <word>" the port is known to differ in (the stack word, the stale leftover)
  std::string expectPath;
  std::int32_t skipMode = -1;
  std::uint64_t skippedTicks = 0;
  std::uint32_t staleLaneBits = 0;   // --stale-lane HEX: the stack word of 0x200518's frame the chase filter's add takes as its fourth lane (not traced; see the header)
  bool staleLaneGiven = false;
  std::int64_t expectShake = -1;     // --expect-shake N: the run fails unless exactly N flyover ticks played a shot with the shake (the trace must hold the library's state: `k6_mode_runs.py run shake`)
  std::int64_t expectSkipped = -1;   // --expect-skipped N: the run fails unless exactly N ticks were skipped by --skip-mode
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--first-tick") == 0) firstTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--last-tick") == 0) lastTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--leftover") == 0) {
      if (std::strcmp(argv[i + 1], "prev") == 0) {
        leftoverFromPrevious = true;
      } else if (std::strcmp(argv[i + 1], "zero") != 0) {
        std::printf("ERROR: --leftover takes zero or prev: got %s\n", argv[i + 1]);
        return 2;
      }
    }
    if (std::strcmp(argv[i], "--expect") == 0) expectPath = argv[i + 1];
    if (std::strcmp(argv[i], "--skip-mode") == 0) skipMode = static_cast<std::int32_t>(std::strtol(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--expect-shake") == 0) {
      char* end = nullptr;
      expectShake = std::strtoll(argv[i + 1], &end, 10);
      if (argv[i + 1][0] == 0 || *end != 0 || expectShake < 0) {
        std::printf("ERROR: --expect-shake takes a count: got %s\n", argv[i + 1]);
        return 2;
      }
    }
    if (std::strcmp(argv[i], "--expect-skipped") == 0) {
      char* end = nullptr;
      expectSkipped = std::strtoll(argv[i + 1], &end, 10);
      if (argv[i + 1][0] == 0 || *end != 0 || expectSkipped < 0) {
        std::printf("ERROR: --expect-skipped takes a count: got %s\n", argv[i + 1]);
        return 2;
      }
    }
    if (std::strcmp(argv[i], "--stale-lane") == 0) {
      char* end = nullptr;
      const unsigned long long bits = std::strtoull(argv[i + 1], &end, 16);
      if (argv[i + 1][0] == 0 || *end != 0 || bits > 0xFFFFFFFFull) {
        std::printf("ERROR: --stale-lane takes the word's bits in hex (up to 8 digits): got %s\n", argv[i + 1]);
        return 2;
      }
      staleLaneBits = static_cast<std::uint32_t>(bits);
      staleLaneGiven = true;
    }
    if (std::strcmp(argv[i], "--poke") == 0) {
      Poke poke;
      if (!parsePoke(argv[i + 1], poke) || (poke.address != cm::kMode && poke.address != cm::kViewChanged)) {
        std::printf("ERROR: --poke T:ADDR:VALUE (hex), the address 0x%X or 0x%X: got %s\n", cm::kMode, cm::kViewChanged, argv[i + 1]);
        return 2;
      }
      pokes.push_back(poke);
    }
  }
  if (!expectPath.empty()) {
    std::ifstream expectFile(expectPath);
    if (!expectFile) {
      std::printf("ERROR: no expected-differences file at %s\n", expectPath.c_str());
      return 2;
    }
    std::string line;
    while (std::getline(expectFile, line)) {
      if (line.empty() || line[0] == '#') continue;
      std::istringstream fields(line);
      std::uint32_t tick = 0;
      std::string word;
      if (!(fields >> tick >> word)) {
        std::printf("ERROR: %s: a line is not '<tick> <word>': %s\n", expectPath.c_str(), line.c_str());
        return 2;
      }
      expectedDifferences.insert({tick, word});
    }
  }
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no trace at %s\n", argv[1]);
      return kExitSkip;
    }
  }
  auto game = assets::GameFiles::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }
  const assets::LoaderRelease& release = game.value->release().loader;
  auto constants = load::loadCameraConstants(image.value);
  if (!constants.ok()) {
    std::printf("ERROR: %s\n", constants.error.c_str());
    return 2;
  }
  std::printf("camera constants from the disc: focal %g, driver drop %g, look-back drop %g, wrap (the turn is its high bound) %g %g %g %g, far %g; position scale %g\n", static_cast<double>(constants.value.focal),
              static_cast<double>(constants.value.driverDrop), static_cast<double>(constants.value.lookBackDrop),
              static_cast<double>(constants.value.lookBackWrap.high), static_cast<double>(constants.value.lookBackWrap.highBy), static_cast<double>(constants.value.lookBackWrap.low),
              static_cast<double>(constants.value.lookBackWrap.lowBy), static_cast<double>(constants.value.farDistance), static_cast<double>(release.positionScale));

  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }
  kamata::sim::CameraState before;  // the oracle's camera at the end of the tick before (posed: the camera's own flag is not a word of the game's memory)
  std::int32_t introCounterBefore = 0;   // the oracle's flyover counter at the end of the tick before: the counter the tick poses from
  std::uint64_t introTicks = 0, introExact = 0, introDifferent = 0, introFirstDifferent = 0, introNodesWrong = 0;
  std::map<std::string, std::uint64_t> introByWord;
  // The shake's inputs at the end of the tick before (the library's `rand` state and the smoothed pair), when the trace holds them (the pointer to the library's record is not zero), and the ticks whose
  // outputs (the state after the draws, the new pair) differ from the oracle's.
  std::uint32_t randomBefore = 0;
  kamata::sim::ShakeState shakeBefore;
  std::uint64_t introShakeTicks = 0, introShakeWrong = 0;
  std::map<std::uint32_t, std::uint64_t> shakePlaces;   // for the shaking ticks: how many draws of other code came before the shake's two, and in how many ticks
  const auto readLibraryState = [&trace]() -> std::optional<std::uint32_t> {
    const std::uint32_t record = trace.read32(cm::kLibraryRecordPointer);
    if (record == 0) return std::nullopt;
    return trace.read32(record + cm::kLibraryStateOffset);
  };
  const auto readShakePair = [&trace]() { return kamata::sim::ShakeState{cm::readFloat(trace, cm::kShakePair), cm::readFloat(trace, cm::kShakePair + 4)}; };
  std::unique_ptr<kamata::sim::ViewData> introView;     // the camera path and the camera's words from the disc, and the course (made from the trace's own race words at the first flyover tick)
  std::unique_ptr<kamata::sim::SimData> introData;
  kamata::sim::RaceCameraModeState modesBefore;   // the oracle's chase filter and mode 2's height at the end of the tick before
  kamata::sim::SegmentFrameRecord frameBefore{};  // the work record's frame (scratchpad +0x880) at the end of the tick before: the leftover of `--leftover prev`
  std::vector<Stretch> stretches;
  std::uint64_t expectedHits = 0, refusedTicks = 0, frozenChaseTicks = 0, lowerHeldTicks = 0, raiseHeldTicks = 0;
  std::set<std::pair<std::uint32_t, std::string>> expectedSeen;
  std::map<std::uint32_t, std::uint64_t> chasePadWords, chaseAngleW, impliedStale;   // the oracle's stack-fed words in mode 1 (the filter's fourth word, the camera angles' w lane)
  std::uint64_t chaseAddTicks = 0, impliedWrong = 0;   // the chase ticks whose filter step ran (the add), and those where the stack word the oracle's fourth word implies is not exactly --stale-lane's
  std::uint64_t chaseTicksCompared = 0, zeroWordDifferentTicks = 0;   // the chase ticks run a second time with the simulation's own stack word (0), and those where some word then differs
  std::map<std::string, std::uint64_t> zeroWordTicks;                 // which words differ with 0, and in how many ticks
  const auto loadRace = [&]() {   // the race the trace holds, from its hub words; the disc makes its camera path, its constants and its course
    auto opened = kamata::load::DiscGame::open(argv[2]);
    if (!opened.ok()) {
      std::printf("ERROR: %s\n", opened.error.c_str());
      return false;
    }
    const kamata::load::RaceSelection selection = kamata::v1::selectionOf(trace.ram());
    auto viewData = opened.value->viewData(selection);
    auto race = opened.value->raceData(selection);
    if (!viewData.ok() || !race.ok()) {
      std::printf("ERROR: the race the trace holds: %s\n", viewData.ok() ? race.error.c_str() : viewData.error.c_str());
      return false;
    }
    introView = std::make_unique<kamata::sim::ViewData>(std::move(viewData.value));
    introData = std::move(race.value.data);
    return true;
  };
  std::uint32_t counter = 0;
  std::uint64_t ticks = 0, compareTicks = 0, exact = 0, different = 0, lookBackTicks = 0, firstDifferent = 0, yScaleWrong = 0;
  std::uint64_t digest = kamata::core::kFnvOffset;
  std::uint64_t secondViewTicks = 0;   // the ticks whose block is the second view's (the two-player race)
  std::map<std::string, std::uint64_t> byWord;
  unsigned shown = 0;
  std::uint32_t firstCounter = 0, lastCounter = 0;
  while (trace.next(counter)) {
    ++ticks;
    // In the two-player race, once its second view is on (the view count word is 2), the camera block holds view 1's: the car is `allCars[1]` and the per-view words are the second of each.
    const std::uint32_t view = trace.read32(cm::kRaceMode) == 6 && trace.read32(cm::kViewCount) == 2 ? 1u : 0u;
    if (view == 1) ++secondViewTicks;
    const std::uint32_t car = trace.read32(cm::kAllCars + 4 * view);
    const std::uint32_t gameMode = trace.read32(cm::kGameMode);
    const kamata::sim::CameraState oracle = cm::readState(trace, view);
    const bool notPorted = skipMode >= 0 && oracle.mode == skipMode;   // --skip-mode N: a mode the port does not have (not compared; counted and printed)
    if (notPorted && gameMode != 0 && counter >= firstTick && counter <= lastTick) ++skippedTicks;
    if (gameMode != 0 && counter >= firstTick && counter <= lastTick && car != 0 && !notPorted) {
      kamata::sim::CameraInput in = cm::readInput(trace, car, view);
      in.positionScale = release.positionScale;
      kamata::sim::RaceCameraUntracedWords untraced;   // zero in the simulation; the oracle's words here
      std::memcpy(&untraced.chaseStackWord, &staleLaneBits, sizeof staleLaneBits);
      kamata::sim::RaceCameraGround ground;
      if (oracle.mode == 1 && kamata::sim::chaseFrozen(in.padsHeld, in.pausedTicks)) ++frozenChaseTicks;
      if (oracle.mode == 2 && (in.pad.held & kamata::sim::kAboveLowerButton) != 0) ++lowerHeldTicks;
      if (oracle.mode == 2 && (in.pad.held & kamata::sim::kAboveRaiseButton) != 0) ++raiseHeldTicks;
      if (oracle.mode == 1) {   // the chase camera's ground test needs the course (the race the trace holds, from the user's disc: made once, like the flyover's)
        if (!introView && !loadRace()) return 2;
        ground = kamata::sim::raceCameraGroundOf(*introData);
        if (leftoverFromPrevious) untraced.frameLeftover = frameBefore;
      }
      kamata::sim::CameraState ours = before;
      kamata::sim::RaceCameraModeState modes = modesBefore;
      bool refused = false;
      try {
        kamata::sim::stepCameraStage(ours, in, constants.value, {.state = modes, .ground = ground, .untraced = untraced}, kamata::sim::ViewButtonRule::GameToggle);
      } catch (const kamata::sim::SimFault& fault) {
        refused = true;
        if (shown < show) std::printf("tick %u: refused: %s\n", counter, fault.what());
      }
      Compared a = compared(ours), b = compared(oracle);
      const std::size_t baseWords = a.words.size();
      {   // what the camera keeps besides the block: the chase filter's four words, mode 2's height word and (while the chase camera runs) the frame record its ground test leaves
        const kamata::sim::RaceCameraModeState theirs = cm::readModeState(trace, view);
        const auto add = [&](const char* name, float x, float y) {
          a.words.push_back({name, bitsOf(x)});
          b.words.push_back({name, bitsOf(y)});
        };
        add("chase.x", modes.chase.x, theirs.chase.x);
        add("chase.y", modes.chase.y, theirs.chase.y);
        add("chase.z", modes.chase.z, theirs.chase.z);
        add("chase.fourthLane", modes.chase.fourthLane, theirs.chase.fourthLane);
        add("aboveHeight", modes.aboveHeight, theirs.aboveHeight);
        if (oracle.mode == 1) {
          const std::uint32_t impliedBits = bitsOf(theirs.chase.fourthLane - modesBefore.chase.fourthLane);   // the stack word, if the add ran: the difference of the oracle's fourth word over the tick
          ++chasePadWords[bitsOf(theirs.chase.fourthLane)];
          ++chaseAngleW[bitsOf(oracle.angles.w)];
          ++impliedStale[impliedBits];
          // --stale-lane is a claim about the original's stack: where the filter's step ran, the oracle's fourth lane must have grown by exactly the fed word: its value at the end of t - 1 plus the fed word, in float, is its value at
          // the end of t (the difference of the two is not the word: the sum rounds once the lane is large, so the growth is checked as the add, not as a subtraction).
          if (staleLaneGiven && !refused && !ours.lookBackPose && !kamata::sim::chaseFrozen(in.padsHeld, in.pausedTicks)) {
            ++chaseAddTicks;
            float fed;
            std::memcpy(&fed, &staleLaneBits, sizeof fed);
            const std::uint32_t grownBits = bitsOf(modesBefore.chase.fourthLane + fed);
            if (grownBits != bitsOf(theirs.chase.fourthLane)) {
              ++impliedWrong;
              if (shown < show) std::printf("tick %u: the oracle's fourth lane %08x is not its previous value plus the fed word %08x (that is %08x)\n", counter, bitsOf(theirs.chase.fourthLane), staleLaneBits, grownBits);
            }
          }
          // What the simulation's own stack word (0) would leave: the same tick run again with it, compared with the oracle (no claim: it is the plain description of D1128's difference).
          if (staleLaneGiven) {
            ++chaseTicksCompared;
            kamata::sim::CameraState zeroCamera = before;
            kamata::sim::RaceCameraModeState zeroModes = modesBefore;
            kamata::sim::RaceCameraUntracedWords zeroUntraced = untraced;
            zeroUntraced.chaseStackWord = 0.0f;
            bool zeroRefused = false;
            try {
              kamata::sim::stepCameraStage(zeroCamera, in, constants.value, {.state = zeroModes, .ground = ground, .untraced = zeroUntraced}, kamata::sim::ViewButtonRule::GameToggle);
            } catch (const kamata::sim::SimFault&) {
              zeroRefused = true;
            }
            std::vector<std::string> differing;
            if (zeroRefused) {
              differing.push_back("(refused)");
            } else {
              Compared z = compared(zeroCamera);
              const auto push = [&z](const char* name, float x) { z.words.push_back({name, bitsOf(x)}); };
              push("chase.x", zeroModes.chase.x);
              push("chase.y", zeroModes.chase.y);
              push("chase.z", zeroModes.chase.z);
              push("chase.fourthLane", zeroModes.chase.fourthLane);
              push("aboveHeight", zeroModes.aboveHeight);
              for (std::size_t i = 0; i < z.words.size() && i < b.words.size(); ++i)
                if (z.words[i].second != b.words[i].second) differing.push_back(z.words[i].first);
            }
            if (!differing.empty()) ++zeroWordDifferentTicks;
            for (const std::string& name : differing) ++zeroWordTicks[name];
          }
        }
      }
      bool same = !refused;
      bool onlyExpected = true;
      for (std::size_t i = 0; i < a.words.size(); ++i) {
        if (i < baseWords) digest = kamata::core::fnv1a64(&b.words[i].second, sizeof(std::uint32_t), digest);
        if (a.words[i].second == b.words[i].second) continue;
        same = false;
        const bool expected = expectedDifferences.count({counter, a.words[i].first}) != 0;
        if (expected) {
          expectedSeen.insert({counter, a.words[i].first});
          ++expectedHits;
        } else {
          onlyExpected = false;
          ++byWord[a.words[i].first];
        }
        if (shown < show && !expected) {
          std::printf("tick %u: %s ours %08x oracle %08x\n", counter, a.words[i].first.c_str(), a.words[i].second, b.words[i].second);
        }
      }
      if (refused) {
        ++refusedTicks;
        onlyExpected = false;
      }
      if (!onlyExpected && shown < show) ++shown;
      if (stretches.empty() || stretches.back().mode != oracle.mode) {
        stretches.push_back({});
        stretches.back().mode = oracle.mode;
        stretches.back().first = counter;
      }
      Stretch& stretch = stretches.back();
      stretch.last = counter;
      ++stretch.ticks;
      if (refused) ++stretch.refused;
      if (compareTicks == 0) firstCounter = counter;
      lastCounter = counter;
      ++compareTicks;
      if (same) {
        ++exact;
        ++stretch.exact;
      } else if (onlyExpected) {
        ++stretch.expected;
      } else {
        if (different == 0) firstDifferent = counter;
        ++different;
        ++stretch.different;
        if (stretch.firstWord.empty() && !refused) {
          stretch.firstDifferent = counter;
          for (std::size_t i = 0; i < a.words.size(); ++i) {
            if (a.words[i].second != b.words[i].second && expectedDifferences.count({counter, a.words[i].first}) == 0) {
              stretch.firstWord = a.words[i].first;
              break;
            }
          }
        } else if (stretch.firstWord.empty()) {
          stretch.firstDifferent = counter;
          stretch.firstWord = "(refused)";
        }
      }
      if (oracle.lookBackPose) ++lookBackTicks;
      if (trace.read32(cm::kProjectionYScaleBlock) != bitsOf(constants.value.projectionYScale)) ++yScaleWrong;   // the block's y scale is the data word the loader reads
    }
    const bool flyoverRunning = gameMode == 0 && (trace.read32(cm::kIntroClock) != 0 || introCounterBefore != 0);   // before its first tick the menus and the load have the same mode word
    if (flyoverRunning && counter >= firstTick && car != 0) {
      if (!introView && !loadRace()) return 2;
      kamata::sim::CameraState ours;
      kamata::sim::IntroCameraInput in;
      in.poseCounter = introCounterBefore;
      in.car = cm::readIntroCar(trace, car);
      kamata::core::LibraryRandomStream random{randomBefore};
      kamata::sim::ShakeState shake;
      // The stage with `others` draws of the library's stream made by other code of the tick before the camera (the engines' sound draws from it too: the trace holds the stream at the end of the tick only).
      const auto stage = [&](std::uint32_t others) {
        ours = before;
        random = kamata::core::LibraryRandomStream{randomBefore};
        for (std::uint32_t i = 0; i < others; ++i) random.value();
        shake = shakeBefore;
        kamata::sim::stepIntroCameraStage(ours, introView->intro, introData->course, constants.value, in, random, shake);
      };
      stage(0);
      kamata::sim::CameraState theirs = oracle;
      bool shakeSame = true;
      if (const std::optional<std::uint32_t> state = readLibraryState(); state) {   // the shake's draws and its smoothed pair, from the oracle's end of t
        const kamata::sim::ShakeState pair = readShakePair();
        const auto samePose = [&](const kamata::sim::CameraState& x) {
          const Compared p = compared(x, false), q = compared(theirs, false);
          for (std::size_t i = 0; i < p.words.size(); ++i) {
            if (p.words[i].second != q.words[i].second) return false;
          }
          return true;
        };
        const bool pairSame = bitsOf(shake.x) == bitsOf(pair.x) && bitsOf(shake.y) == bitsOf(pair.y);
        std::uint32_t between = 0;   // the draws the oracle's stream made from the tick before to this one
        for (kamata::core::LibraryRandomStream walk{randomBefore}; walk.state != *state && between < 64; ++between) walk.value();
        ++introShakeTicks;
        if (random.state == randomBefore) {   // a shot with no shake: the stage draws nothing and the pair stands
          shakeSame = pairSame;
        } else {                              // the shake's two draws are the k-th and the next of the tick's: the place the pose says
          shakeSame = false;
          // Kamata's order: the cars' sound draws in `sim::step`, before the view's camera, so the shake's two draws are the last two of the tick (all the other draws come before them).
          for (std::uint32_t k = between >= 2 ? between - 2 : 0; k + 2 <= between && !shakeSame; ++k) {
            stage(k);
            if (samePose(ours) && bitsOf(shake.x) == bitsOf(pair.x) && bitsOf(shake.y) == bitsOf(pair.y)) {
              shakeSame = true;
              ++shakePlaces[k];
            }
          }
          if (!shakeSame) stage(0);
        }
        if (!shakeSame) {
          ++introShakeWrong;
          if (shown < show) std::printf("tick %u (flyover counter %d): the shake's state: the stream made %u draws, pair ours %08x %08x, oracle %08x %08x\n", counter, introCounterBefore, between, bitsOf(shake.x), bitsOf(shake.y), bitsOf(pair.x), bitsOf(pair.y));
        }
      }
      const Compared a = compared(ours, false), b = compared(theirs, false);
      bool same = true;
      for (std::size_t i = 0; i < a.words.size(); ++i) {
        if (a.words[i].second == b.words[i].second) continue;
        same = false;
        ++introByWord[a.words[i].first];
        if (shown < show) std::printf("tick %u (flyover counter %d): %s ours %08x oracle %08x\n", counter, introCounterBefore, a.words[i].first.c_str(), a.words[i].second, b.words[i].second);
      }
      if (ours.ownNode != static_cast<std::int32_t>(trace.read32(cm::kIntroNode))) {
        same = false;
        ++introNodesWrong;
        if (shown < show) std::printf("tick %u (flyover counter %d): node ours %d oracle %d\n", counter, introCounterBefore, ours.ownNode, static_cast<std::int32_t>(trace.read32(cm::kIntroNode)));
      }
      same = same && shakeSame;
      if (!same && shown < show) ++shown;
      ++introTicks;
      if (same) ++introExact;
      else {
        if (introDifferent == 0) introFirstDifferent = counter;
        ++introDifferent;
      }
    }
    introCounterBefore = static_cast<std::int32_t>(trace.read32(cm::kIntroClock));
    if (const std::optional<std::uint32_t> state = readLibraryState(); state) {
      randomBefore = *state;
      shakeBefore = readShakePair();
    }
    before = oracle;
    before.posed = true;
    before.hasOwnNode = gameMode == 0;
    before.ownNode = static_cast<std::int32_t>(trace.read32(cm::kIntroNode));
    modesBefore = cm::readModeState(trace, view);
    if (const std::uint32_t work = trace.read32(cm::kWorkPointer); work != 0) frameBefore = cm::readFrameRecord(trace, work + cm::kFrameInWorkRecord);
    for (const Poke& poke : pokes) {   // the state the next tick starts from
      if (poke.tick != counter) continue;
      if (poke.address == cm::kMode) before.mode = static_cast<std::int32_t>(poke.value);
      if (poke.address == cm::kViewChanged) before.viewChanged = poke.value != 0;
    }
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  std::printf("%llu ticks in the trace (trace hash %016llx), %llu compared (counters %u to %u, %llu in look-back): %llu exact, %llu differ",
              static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(trace.traceHash()), static_cast<unsigned long long>(compareTicks), firstCounter, lastCounter,
              static_cast<unsigned long long>(lookBackTicks), static_cast<unsigned long long>(exact), static_cast<unsigned long long>(different));
  if (different != 0) std::printf(" (first at counter %llu)", static_cast<unsigned long long>(firstDifferent));
  std::printf("\nthe camera block's y scale differs from the data word in %llu ticks\noracle camera words digest %016llx\n", static_cast<unsigned long long>(yScaleWrong),
              static_cast<unsigned long long>(digest));
  for (const Stretch& s : stretches) {
    if (s.mode == 0 && stretches.size() == 1) break;   // the old recordings: one stretch of mode 0, nothing to say
    std::printf("  mode %d, counters %u to %u: %llu ticks, %llu exact, %llu differ, %llu expected-differ, %llu refused", s.mode, s.first, s.last, static_cast<unsigned long long>(s.ticks),
                static_cast<unsigned long long>(s.exact), static_cast<unsigned long long>(s.different), static_cast<unsigned long long>(s.expected), static_cast<unsigned long long>(s.refused));
    if (s.different != 0) std::printf(" (first at %u: %s)", s.firstDifferent, s.firstWord.c_str());
    std::printf("\n");
  }
  if (!stretches.empty() && stretches.size() > 1)
    std::printf("the chase camera in a paused tick (pads held and the pause's tick count above zero): %llu; mode 2 with button 4 held %llu ticks, with button 1 held %llu\n", static_cast<unsigned long long>(frozenChaseTicks),
                static_cast<unsigned long long>(lowerHeldTicks), static_cast<unsigned long long>(raiseHeldTicks));
  if (!chasePadWords.empty()) {
    std::printf("the oracle's chase filter fourth word (0x1DBFBCC) takes %zu distinct values in the chase camera's ticks (it grows by the stack word each tick), the camera angles' w lane (0x1DE0E1C) %zu\n", chasePadWords.size(), chaseAngleW.size());
    std::printf("the stack word as the difference of the filter's fourth word over each such tick:");
    for (const auto& [bits, count] : impliedStale) std::printf(" %08x x%llu", bits, static_cast<unsigned long long>(count));
    std::printf("\n");
  }
  if (staleLaneGiven) {
    std::printf("the oracle's fourth lane grew by exactly the fed stack word %08x in %llu of %llu chase ticks whose filter step ran\n", staleLaneBits, static_cast<unsigned long long>(chaseAddTicks - impliedWrong),
                static_cast<unsigned long long>(chaseAddTicks));
    std::printf("with the simulation's own stack word (0) instead, %zu words would differ from the oracle's, in %llu of %llu chase ticks:", zeroWordTicks.size(), static_cast<unsigned long long>(zeroWordDifferentTicks),
                static_cast<unsigned long long>(chaseTicksCompared));
    for (const auto& [name, count] : zeroWordTicks) std::printf(" %s x%llu", name.c_str(), static_cast<unsigned long long>(count));
    std::printf("\n");
  }
  bool badStaleLane = false;
  if (impliedWrong != 0) {
    std::printf("ERROR: the oracle's fourth lane did not grow by exactly the fed stack word %08x in %llu chase ticks\n", staleLaneBits, static_cast<unsigned long long>(impliedWrong));
    badStaleLane = true;
  }
  if (staleLaneGiven && chaseAddTicks == 0) {
    std::printf("ERROR: --stale-lane was given and no chase tick ran its filter step: nothing proves the word\n");
    badStaleLane = true;
  }
  if (skippedTicks != 0) std::printf("%llu ticks with the mode word %d are not compared (the port does not have that mode: --skip-mode)\n", static_cast<unsigned long long>(skippedTicks), skipMode);
  bool badSkipped = false;
  if (expectSkipped >= 0 && static_cast<std::uint64_t>(expectSkipped) != skippedTicks) {
    std::printf("ERROR: --expect-skipped %lld, and %llu ticks were skipped\n", static_cast<long long>(expectSkipped), static_cast<unsigned long long>(skippedTicks));
    badSkipped = true;
  }
  std::uint64_t shakingTicks = 0;
  for (const auto& place : shakePlaces) shakingTicks += place.second;
  bool badShake = false;
  if (expectShake >= 0 && static_cast<std::uint64_t>(expectShake) != shakingTicks) {
    std::printf("ERROR: --expect-shake %lld, and %llu flyover ticks played the shake\n", static_cast<long long>(expectShake), static_cast<unsigned long long>(shakingTicks));
    badShake = true;
  }
  bool staleExpectation = false;
  for (const auto& e : expectedDifferences) {
    if (e.first < firstTick || e.first > lastTick || expectedSeen.count(e) != 0) continue;
    std::printf("ERROR: expected difference not seen: tick %u %s\n", e.first, e.second.c_str());
    staleExpectation = true;
  }
  if (!expectedDifferences.empty()) std::printf("%llu expected differences seen\n", static_cast<unsigned long long>(expectedHits));
  if (secondViewTicks != 0) std::printf("the two-player race's second view: %llu ticks whose camera block is view 1's, compared as such\n", static_cast<unsigned long long>(secondViewTicks));
  for (const auto& [name, count] : byWord) std::printf("  %-28s %llu ticks\n", name.c_str(), static_cast<unsigned long long>(count));
  if (introTicks != 0) {
    std::printf("the flyover: %llu ticks compared: %llu exact, %llu differ", static_cast<unsigned long long>(introTicks), static_cast<unsigned long long>(introExact), static_cast<unsigned long long>(introDifferent));
    if (introDifferent != 0) std::printf(" (first at counter %llu; the node differs in %llu)", static_cast<unsigned long long>(introFirstDifferent), static_cast<unsigned long long>(introNodesWrong));
    std::printf("\n");
    if (introShakeTicks != 0) {
      std::printf("the flyover's shake state (the library's rand and the smoothed pair): %llu ticks compared, %llu differ\n", static_cast<unsigned long long>(introShakeTicks), static_cast<unsigned long long>(introShakeWrong));
      for (const auto& [others, count] : shakePlaces) std::printf("  the shake's draws came after %u draws of other code: %llu ticks\n", others, static_cast<unsigned long long>(count));
    }
    for (const auto& [name, count] : introByWord) std::printf("  %-28s %llu ticks\n", name.c_str(), static_cast<unsigned long long>(count));
  }
  return different == 0 && introDifferent == 0 && yScaleWrong == 0 && introShakeWrong == 0 && !badShake && !staleExpectation && !badStaleLane && !badSkipped && compareTicks + introTicks != 0 ? 0 : 1;
}
