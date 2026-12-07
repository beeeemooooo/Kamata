#include "ui/menu/screens/runner_99_trial/runner_99_trial.h"

#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/machine/race_start.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/screens/trial99_champion/trial99_champion.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;

namespace {

// 0x2836F8 (the jal's address plus 8, from the disassembly: no walk reaches the 99 Trial runner yet).
constexpr Site kCueHead = 0x283740, kCueSound = 0x283750, kLayoutEntry = 0x2837A4, kLayoutCarDone = 0x28380C, kMusicQuery = 0x283988, kMusicStart = 0x28399C, kEnterLeave = 0x2839C8;

constexpr std::uint32_t kModeTrial = 4, kLaps = 99, kStateLeave = 0x11;
constexpr std::uint32_t kCueSoundId = 0x231;
constexpr int kCueCounter = 0x3C;
constexpr std::uint32_t kPrefixClass = 0x1E2D14A, kPrefixMode = 0x1E2D14C;
constexpr std::size_t kLeaveTo = blockIndex(0x1E30870);

struct TrialPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
};

MenuResult raceStart(MenuKit& kit) {
  runner_start::RaceStartWords words;   // the champion page's confirm clears the course, the time of day and the direction
  words.classWord = kModeTrial;   // 0x1DBFCEC = 4
  words.laps = kLaps;
  words.mode = kModeTrial;
  words.variant = runner::prefixHalf(kit, kPrefixMode);
  return runner_start::raceStart(kit, words);
}

}  // namespace

MenuResult stepRunner99Trial(MenuKit& kit, std::size_t row) {
  TrialPool s = readPool<TrialPool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  if (state != 3) s.carEntered = 0;
  if (state != 4) s.cardEntered = 0;

  runner::selectCue(kit, {kCueHead, kCueSound}, kCueSoundId, kCueCounter, 3);

  MenuResult result;
  if (state == 0) ++state;
  if (state == 1) {   // the mode word is the runner's (4); the record's mode half and class are set here
    kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutTrial99]);
    runner::setPrefixHalf(kit, kPrefixMode, 1);
    ++state;
    runner::setPrefixHalf(kit, kPrefixClass, 0);
  }
  if (state == 2) {
    const std::size_t championRow = static_cast<std::size_t>(findScreenByName("trial99_champion"));
    result = stepTrial99Champion(kit, championRow);
  } else if (state == 3) {
    const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
    result = runner::stepEntered(
        s.carEntered,
        [&] {
          SelectCarArgs args;
          args.mode = kModeTrial;
          enterSelectCar(kit, carRow, args);
        },
        [&] { return stepSelectCar(kit, carRow); });
    if (result.kind != MenuResultKind::Stay || kit.word(word::kFlag) != 0xB) {
      writePool(kit.state(), row, s);
      return result;
    }
    runner::finishCarSelect(kit, kLayoutCarDone, outside_word::kLayoutTrial99);
  } else if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    result = runner::stepEntered(
        s.cardEntered,
        [&] {
          SelectCourseArgs args;
          args.skipSite = 0x283828;
          args.mode = kModeTrial;
          args.classId = kModeTrial;
          enterSelectCourse(kit, courseRow, args);
        },
        [&] { return stepSelectCourse(kit, courseRow); });
    if (result.kind != MenuResultKind::Stay) {
      writePool(kit.state(), row, s);
      return result;
    }
    if (selectCourseFinished(kit.state(), courseRow)) ++state;
  } else if (state == kStateLeave) {
    runner::restoreMenuMusic(kit, kMusicQuery, kMusicStart);
    kit.enterScreen(kEnterLeave, kit.word(kLeaveTo) == 2 ? 0x19 : 0x14, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  }
  writePool(kit.state(), row, s);
  if (state >= 5 && state < 0xB) return raceStart(kit);   // the game's Now Loading is the flow's loading screen
  return result;
}

}  // namespace kamata::ui::menu
