#include "ui/menu/screens/runner_duel/runner_duel.h"

#include "ui/menu/kit/ext/course_type_page.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/screens/duel_pairing/duel_pairing.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;

namespace {

// 0x282A00 (the jal's address plus 8, from the disassembly: no walk reaches the Duel runner yet).
constexpr Site kCueHead = 0x282A54, kCueSound = 0x282A64, kLayoutCarDone = 0x282B68;
constexpr Site kMusicQuery = 0x282CEC, kMusicStart = 0x282CFC, kEnterStatus = 0x282D40, kEnterRecords = 0x282D64;

constexpr std::uint32_t kRunnerGroup = 5;
constexpr std::uint32_t kModeDuel = 1;
constexpr std::uint32_t kStateReport = 0xF;   // the results hand back here
constexpr std::uint32_t kCueSoundId = 0x229;
constexpr int kCueCounter = 0x1E;
constexpr std::uint32_t kRoyalMode = 2, kLaps = 3, kLeaveMusicTrack = 4;
constexpr std::uint32_t kPrefixMode = 0x1E2D14C, kPrefixIntro = 0x1E2D144;
constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858), kLeaveTo = blockIndex(0x1E30870);
constexpr std::uint32_t kCourseTypeCount = 2;

// The runner's own words: which sub-screens it has entered (they keep their state in their own pools, so the runner enters each once).
struct DuelRunnerPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
};

MenuResult raceStart(MenuKit& kit, std::size_t pairingRow) {
  const DuelChoice choice = duelChoice(kit.state(), pairingRow);
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.code = kRunnerGroup;
  result.payload[race_start::kCourse] = choice.course;
  result.payload[race_start::kTimeOfDay] = choice.timeOfDay;
  result.payload[race_start::kClass] = choice.opponent;
  result.payload[race_start::kRound] = 0;
  result.payload[race_start::kLaps] = kLaps;
  result.payload[race_start::kReverse] = choice.reverse;
  result.payload[race_start::kCar] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car));
  result.payload[race_start::kPoints] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().points_to_unlock));
  result.payload[race_start::kMode] = kModeDuel;
  result.payload[race_start::kVariant] = runner::prefixHalf(kit, kPrefixMode);
  return result;
}

// State 0xF: the results hand back here. The loader is done at once (the host keeps the menus' art loaded across the race, D1724); the music goes back to track 4 unless it is playing; the leave is by `0x1E30870`.
void leaveAfterResults(MenuKit& kit) {
  if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != static_cast<std::int32_t>(kLeaveMusicTrack)) kit.sound(kMusicStart, SoundFn::MusicStart, {static_cast<std::int32_t>(kLeaveMusicTrack), 0});
  const std::uint32_t to = kit.word(kLeaveTo);
  if (to == 1) {
    kit.word(word::kPrelude) = kPreludeProfileAndHelp;
    runner::setPrefixHalf(kit, kPrefixIntro, 1);
    kit.word(word::kState) = 0;
    kit.word(word::kSelV) = 0;
  } else if (to == 0) {
    kit.enterScreen(kEnterStatus, 0x14, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  } else if (to == 2) {
    kit.enterScreen(kEnterRecords, 0x19, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  }
}

}  // namespace

MenuResult stepRunnerDuel(MenuKit& kit, std::size_t row) {
  DuelRunnerPool pool = readPool<DuelRunnerPool>(kit.state(), row);
  const std::size_t pairingRow = static_cast<std::size_t>(findScreenByName("duel_pairing"));
  std::uint32_t& state = kit.word(word::kState);
  if (state != 3) pool.carEntered = 0;
  if (state != 4) pool.cardEntered = 0;

  std::uint32_t& cue = kit.word(kCueCounterWord);
  ++cue;
  if (static_cast<int>(cue) == kCueCounter && state < 3) {
    kit.sound(kCueHead, SoundFn::Fn2A0898, {});
    kit.sound(kCueSound, SoundFn::SoundStart, {static_cast<std::int32_t>(kCueSoundId), 0xFFFF, 3});
  }

  MenuResult result;
  if (state == 0) {   // the mode word is the runner's: 1 is the Duel
    ++state;
    kit.word(word::kSelV) = 0;
    kit.word(word::kSelVPrev) = 0;
  }
  if (state == 1) {
    result = stepDuelPairing(kit, pairingRow);
  } else if (state == 2) {
    if (runner::prefixHalf(kit, kPrefixMode) == kRoyalMode) {
      state = 1;
    } else {
      kit::ext::courseTypeControl(kit, kCourseTypeCount);
      kit::ext::courseTypeDraw(kit, kCourseTypeCount);
      if (kit.word(word::kSubMode) == 0) {
        kit.word(word::kTextId) = 9;
      } else {
        if (kit.word(word::kCounter) != 0x78 && kit.word(word::kTextId) < 10) {
          writePool(kit.state(), row, pool);
          return result;
        }
        kit.word(word::kTextId) = kit.word(word::kSelV) + 10;
      }
    }
  } else if (state == 3) {
    const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
    if (pool.carEntered == 0) {
      const DuelChoice choice = duelChoice(kit.state(), pairingRow);
      SelectCarArgs args;
      args.mode = kModeDuel;
      args.course = choice.course;
      args.reverse = choice.reverse;
      enterSelectCar(kit, carRow, args);
      pool.carEntered = 1;
    }
    result = stepSelectCar(kit, carRow);
    if (result.kind != MenuResultKind::Stay) {
      writePool(kit.state(), row, pool);
      return result;
    }
    if (kit.word(word::kFlag) == 0xB) {   // the car select hands over: the runner's layout block again, the flag cleared
      kit.layoutBlock(kLayoutCarDone, kit.state().outside[outside_word::kLayoutDuel]);
      kit.word(word::kFlag) = 0;
      kit.word(word::kSelHPrev) = kit.word(word::kSelH);
      kit.word(word::kCounter) = 0;
    }
    if (state == 2) kit.word(word::kSelV) = 1;   // the car select went back
  } else if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    if (pool.cardEntered == 0) {
      const DuelChoice choice = duelChoice(kit.state(), pairingRow);
      SelectCourseArgs args;
      args.skipSite = 0x282B9C;
      args.mode = kModeDuel;
      args.course = choice.course;
      args.timeOfDay = choice.timeOfDay;
      args.classId = choice.opponent;
      args.reverse = choice.reverse;
      enterSelectCourse(kit, courseRow, args);
      pool.cardEntered = 1;
    }
    result = stepSelectCourse(kit, courseRow);
    if (result.kind != MenuResultKind::Stay) {
      writePool(kit.state(), row, pool);
      return result;
    }
    if (selectCourseFinished(kit.state(), courseRow)) ++state;
  } else if (state == kStateReport) {
    leaveAfterResults(kit);
  }
  writePool(kit.state(), row, pool);
  // State 5 on: the game's Now Loading is the flow's loading screen (as the Grand Prix runner's).
  if (state >= 5 && state < kStateReport) return raceStart(kit, pairingRow);
  return result;
}

}  // namespace kamata::ui::menu
