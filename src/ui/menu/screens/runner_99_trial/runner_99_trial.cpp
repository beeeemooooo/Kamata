#include "ui/menu/screens/runner_99_trial/runner_99_trial.h"

#include "ui/menu/kit/ext/runner_support.h"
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

constexpr std::uint32_t kRunnerGroup = 5, kModeTrial = 4, kLaps = 99, kStateLeave = 0x11;
constexpr std::uint32_t kCueSoundId = 0x231;
constexpr int kCueCounter = 0x3C;
constexpr std::uint32_t kPrefixClass = 0x1E2D14A, kPrefixMode = 0x1E2D14C;
constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858), kLeaveTo = blockIndex(0x1E30870);

struct TrialPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
};

MenuResult raceStart(MenuKit& kit) {
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.code = kRunnerGroup;
  result.payload[race_start::kCourse] = 0;   // the champion page's confirm clears the course, the time of day and the direction
  result.payload[race_start::kTimeOfDay] = 0;
  result.payload[race_start::kClass] = kModeTrial;   // 0x1DBFCEC = 4
  result.payload[race_start::kRound] = 0;
  result.payload[race_start::kLaps] = kLaps;
  result.payload[race_start::kReverse] = 0;
  result.payload[race_start::kCar] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car));
  result.payload[race_start::kPoints] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().points_to_unlock));
  result.payload[race_start::kMode] = kModeTrial;
  result.payload[race_start::kVariant] = runner::prefixHalf(kit, kPrefixMode);
  return result;
}

}  // namespace

MenuResult stepRunner99Trial(MenuKit& kit, std::size_t row) {
  TrialPool s = readPool<TrialPool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  if (state != 3) s.carEntered = 0;
  if (state != 4) s.cardEntered = 0;

  std::uint32_t& cue = kit.word(kCueCounterWord);
  ++cue;
  if (static_cast<int>(cue) == kCueCounter && state < 3) {
    kit.sound(kCueHead, SoundFn::Fn2A0898, {});
    kit.sound(kCueSound, SoundFn::SoundStart, {static_cast<std::int32_t>(kCueSoundId), 0xFFFF, 3});
  }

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
    if (s.carEntered == 0) {
      SelectCarArgs args;
      args.mode = kModeTrial;
      enterSelectCar(kit, carRow, args);
      s.carEntered = 1;
    }
    result = stepSelectCar(kit, carRow);
    if (result.kind != MenuResultKind::Stay || kit.word(word::kFlag) != 0xB) {
      writePool(kit.state(), row, s);
      return result;
    }
    kit.layoutBlock(kLayoutCarDone, kit.state().outside[outside_word::kLayoutTrial99]);
    kit.word(word::kFlag) = 0;
    kit.word(word::kSelHPrev) = kit.word(word::kSelH);
    kit.word(word::kCounter) = 0;
  } else if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    if (s.cardEntered == 0) {
      SelectCourseArgs args;
      args.skipSite = 0x283828;
      args.mode = kModeTrial;
      args.classId = kModeTrial;
      enterSelectCourse(kit, courseRow, args);
      s.cardEntered = 1;
    }
    result = stepSelectCourse(kit, courseRow);
    if (result.kind != MenuResultKind::Stay) {
      writePool(kit.state(), row, s);
      return result;
    }
    if (selectCourseFinished(kit.state(), courseRow)) ++state;
  } else if (state == kStateLeave) {
    if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != 4) kit.sound(kMusicStart, SoundFn::MusicStart, {4, 0});
    kit.enterScreen(kEnterLeave, kit.word(kLeaveTo) == 2 ? 0x19 : 0x14, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  }
  writePool(kit.state(), row, s);
  if (state >= 5 && state < 0xB) return raceStart(kit);   // the game's Now Loading is the flow's loading screen
  return result;
}

}  // namespace kamata::ui::menu
