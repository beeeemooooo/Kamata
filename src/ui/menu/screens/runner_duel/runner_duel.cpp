#include "ui/menu/screens/runner_duel/runner_duel.h"

#include "ui/menu/kit/ext/course_type_page.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/machine/race_start.h"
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

constexpr std::uint32_t kModeDuel = 1;
constexpr std::uint32_t kStateReport = 0xF;   // the results hand back here
constexpr std::uint32_t kCueSoundId = 0x229;
constexpr int kCueCounter = 0x1E;
constexpr std::uint32_t kRoyalMode = 2, kLaps = 3;
constexpr std::uint32_t kPrefixMode = 0x1E2D14C, kPrefixIntro = 0x1E2D144;
constexpr std::size_t kLeaveTo = blockIndex(0x1E30870);
constexpr std::uint32_t kCourseTypeCount = 2;

// The runner's own words: which sub-screens it has entered (they keep their state in their own pools, so the runner enters each once).
struct DuelRunnerPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
};

MenuResult raceStart(MenuKit& kit, std::size_t pairingRow) {
  const DuelChoice choice = duelChoice(kit.state(), pairingRow);
  runner_start::RaceStartWords words;
  words.course = choice.course;
  words.timeOfDay = choice.timeOfDay;
  words.classWord = choice.opponent;
  words.laps = kLaps;
  words.reverse = choice.reverse;
  words.mode = kModeDuel;
  words.variant = runner::prefixHalf(kit, kPrefixMode);
  return runner_start::raceStart(kit, words);
}

// State 0xF: the results hand back here. The loader is done at once (the host keeps the menus' art loaded across the race, D1724); the music goes back to track 4 unless it is playing; the leave is by `0x1E30870`.
void leaveAfterResults(MenuKit& kit) {
  runner::restoreMenuMusic(kit, kMusicQuery, kMusicStart);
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

// State 2: the course type page (the Royal mode goes back to the pairing). False when the tick ends here (the hint waits for its text).
bool stepCourseTypeState(MenuKit& kit) {
  std::uint32_t& state = kit.word(word::kState);
  if (runner::prefixHalf(kit, kPrefixMode) == kRoyalMode) {
    state = 1;
    return true;
  }
  kit::ext::courseTypeControl(kit, kCourseTypeCount);
  kit::ext::courseTypeDraw(kit, kCourseTypeCount);
  if (kit.word(word::kSubMode) == 0) {
    kit.word(word::kTextId) = 9;
  } else {
    if (kit.word(word::kCounter) != 0x78 && kit.word(word::kTextId) < 10) return false;
    kit.word(word::kTextId) = kit.word(word::kSelV) + 10;
  }
  return true;
}

// State 3: the car select, entered once. False when the tick ends here (the select hands up another result).
bool stepCarState(MenuKit& kit, DuelRunnerPool& pool, std::size_t pairingRow, MenuResult& result) {
  const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
  result = runner::stepEntered(
      pool.carEntered,
      [&] {
        const DuelChoice choice = duelChoice(kit.state(), pairingRow);
        SelectCarArgs args;
        args.mode = kModeDuel;
        args.course = choice.course;
        args.reverse = choice.reverse;
        enterSelectCar(kit, carRow, args);
      },
      [&] { return stepSelectCar(kit, carRow); });
  if (result.kind != MenuResultKind::Stay) return false;
  if (kit.word(word::kFlag) == 0xB) runner::finishCarSelect(kit, kLayoutCarDone, outside_word::kLayoutDuel);   // the car select hands over: the runner's layout block follows
  if (kit.word(word::kState) == 2) kit.word(word::kSelV) = 1;   // the car select went back
  return true;
}

// State 4: the course select, entered once. False when the tick ends here.
bool stepCourseState(MenuKit& kit, DuelRunnerPool& pool, std::size_t pairingRow, MenuResult& result) {
  const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
  result = runner::stepEntered(
      pool.cardEntered,
      [&] {
        const DuelChoice choice = duelChoice(kit.state(), pairingRow);
        SelectCourseArgs args;
        args.skipSite = 0x282B9C;
        args.mode = kModeDuel;
        args.course = choice.course;
        args.timeOfDay = choice.timeOfDay;
        args.classId = choice.opponent;
        args.reverse = choice.reverse;
        enterSelectCourse(kit, courseRow, args);
      },
      [&] { return stepSelectCourse(kit, courseRow); });
  if (result.kind != MenuResultKind::Stay) return false;
  if (selectCourseFinished(kit.state(), courseRow)) ++kit.word(word::kState);
  return true;
}

}  // namespace

MenuResult stepRunnerDuel(MenuKit& kit, std::size_t row) {
  DuelRunnerPool pool = readPool<DuelRunnerPool>(kit.state(), row);
  const std::size_t pairingRow = static_cast<std::size_t>(findScreenByName("duel_pairing"));
  std::uint32_t& state = kit.word(word::kState);
  if (state != 3) pool.carEntered = 0;
  if (state != 4) pool.cardEntered = 0;

  runner::selectCue(kit, {kCueHead, kCueSound}, kCueSoundId, kCueCounter, 3);

  MenuResult result;
  if (state == 0) {   // the mode word is the runner's: 1 is the Duel
    ++state;
    kit.word(word::kSelV) = 0;
    kit.word(word::kSelVPrev) = 0;
  }
  bool goOn = true;   // false: the tick ends here, with the result the state handed up
  if (state == 1) {
    result = stepDuelPairing(kit, pairingRow);
  } else if (state == 2) {
    goOn = stepCourseTypeState(kit);
  } else if (state == 3) {
    goOn = stepCarState(kit, pool, pairingRow, result);
  } else if (state == 4) {
    goOn = stepCourseState(kit, pool, pairingRow, result);
  } else if (state == kStateReport) {
    leaveAfterResults(kit);
  }
  writePool(kit.state(), row, pool);
  if (!goOn) return result;
  // State 5 on: the game's Now Loading is the flow's loading screen (as the Grand Prix runner's).
  if (state >= 5 && state < kStateReport) return raceStart(kit, pairingRow);
  return result;
}

}  // namespace kamata::ui::menu
