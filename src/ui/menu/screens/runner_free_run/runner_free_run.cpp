#include "ui/menu/screens/runner_free_run/runner_free_run.h"

#include "ui/menu/kit/ext/course_list.h"
#include "ui/menu/kit/ext/course_type_page.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/machine/race_start.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace pages = kit::ext::course_list;

namespace {

// 0x283308 (the jal's address plus 8, from the disassembly: no walk reaches the Free Run runner yet).
constexpr Site kCueHead = 0x283358, kCueSound = 0x283368, kLayoutEntry = 0x2833EC, kLayoutBack = 0x28344C, kEnterMode = 0x28345C, kLayoutCarDone = 0x283528;
constexpr Site kMusicQuery = 0x28367C, kMusicStart = 0x28368C, kEnterLeave = 0x2836D0;

constexpr std::uint32_t kModeFreeRun = 3;
constexpr std::uint32_t kStateLeave = 0xE;
constexpr std::uint32_t kCueSoundId = 0x22F;
constexpr int kCueCounter = 0x3C;
constexpr std::uint32_t kLayoutDefaultSelection = 3;
constexpr std::uint32_t kPrefixIntro = 0x1E2D144, kModeUnlockSecond = 0x1E2D1A1, kPrefixMode = 0x1E2D14C;
constexpr std::size_t kLeaveTo = blockIndex(0x1E30870);

struct FreeRunPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
  pages::CourseWords words;
};

MenuResult raceStart(MenuKit& kit, const FreeRunPool& s) {
  runner_start::RaceStartWords words;
  words.course = s.words.course;
  words.timeOfDay = s.words.timeOfDay;
  words.reverse = s.words.reverse;
  words.mode = kModeFreeRun;
  words.variant = runner::prefixHalf(kit, kPrefixMode);
  return runner_start::raceStart(kit, words);
}

// State 0xE: the results hand back here (the loader is done at once, D1724; the music goes back to track 4 unless it is playing).
void leaveAfterResults(MenuKit& kit) {
  runner::restoreMenuMusic(kit, kMusicQuery, kMusicStart);
  const std::uint32_t to = kit.word(kLeaveTo);
  if (to == 1) {
    runner::setPrefixHalf(kit, kPrefixIntro, 1);
    kit.word(word::kState) = 0;
    kit.word(word::kPrelude) = kPreludeProfileAndHelp;
    kit.word(word::kSelV) = 0;
  } else {
    kit.enterScreen(kEnterLeave, to == 0 ? 0x14 : 0x19, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  }
}

// State 1: the course list. A cancel (the state back to 0) goes back to the mode list, or to the status report when the entry is new.
void stepCourseListState(MenuKit& kit, FreeRunPool& s) {
  std::uint32_t& state = kit.word(word::kState);
  pages::courseListControl(kit, kModeFreeRun, s.words);
  pages::courseLengthText(kit);
  pages::courseListDraw(kit);
  if (state == 0) {
    if (runner::prefixWord(kit, kPrefixIntro) == 0) {
      kit.word(word::kSubMode) = 0;
      kit.layoutBlock(kLayoutBack, kit.state().outside[outside_word::kLayoutPage]);
      kit.enterScreen(kEnterMode, 0x1A, 4, 1);
      kit.word(word::kSelH) = runner::slotByte(kit, kModeUnlockSecond) == 0 ? 2u : kLayoutDefaultSelection;
    } else {
      kit.enterScreen(kEnterLeave, 0x14, 3, 1);
      kit.word(word::kPrelude) = kPreludeHelpStrip;
    }
  }
}

// State 3: the course type page. False when the tick ends here (the hint waits for its text).
bool stepCourseTypeState(MenuKit& kit, std::uint32_t kinds) {
  kit::ext::courseTypeControl(kit, static_cast<int>(kinds));
  kit::ext::courseTypeDraw(kit, static_cast<int>(kinds));
  if (kit.word(word::kSubMode) == 0) {
    kit.word(word::kTextId) = 0x14;
  } else {
    if (kit.word(word::kCounter) != 0x78 && kit.word(word::kSelV) == 0 && kit.word(word::kTextId) < 0x15) return false;
    kit.word(word::kTextId) = kit.word(word::kSelV) + 0x15;
  }
  return true;
}

// State 4: the car select, entered once. False when the tick ends here (the select goes on, or hands up another result).
bool stepCarState(MenuKit& kit, FreeRunPool& s, MenuResult& result) {
  const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
  result = runner::stepEntered(
      s.carEntered,
      [&] {
        SelectCarArgs args;
        args.mode = kModeFreeRun;
        args.course = s.words.course;
        args.reverse = s.words.reverse;
        enterSelectCar(kit, carRow, args);
      },
      [&] { return stepSelectCar(kit, carRow); });
  if (result.kind != MenuResultKind::Stay || kit.word(word::kFlag) != 0xB) return false;
  runner::finishCarSelect(kit, kLayoutCarDone, outside_word::kLayoutFreeRun);
  return true;
}

// State 5: the course select, entered once. False when the tick ends here.
bool stepCourseState(MenuKit& kit, FreeRunPool& s, MenuResult& result) {
  const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
  result = runner::stepEntered(
      s.cardEntered,
      [&] {
        SelectCourseArgs args;
        args.skipSite = 0x283544;
        args.mode = kModeFreeRun;
        args.course = s.words.course;
        args.timeOfDay = s.words.timeOfDay;
        args.reverse = s.words.reverse;
        enterSelectCourse(kit, courseRow, args);
      },
      [&] { return stepSelectCourse(kit, courseRow); });
  if (result.kind != MenuResultKind::Stay) return false;
  if (selectCourseFinished(kit.state(), courseRow)) ++kit.word(word::kState);
  return true;
}

}  // namespace

MenuResult stepRunnerFreeRun(MenuKit& kit, std::size_t row) {
  FreeRunPool s = readPool<FreeRunPool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  if (state != 4) s.carEntered = 0;
  if (state != 5) s.cardEntered = 0;

  runner::selectCue(kit, {kCueHead, kCueSound}, kCueSoundId, kCueCounter, 3);
  const std::uint32_t kinds = runner::courseKinds(kit);

  MenuResult result;
  if (state == 0) {
    kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutFreeRun]);
    ++state;
  }
  bool goOn = true;   // false: the tick ends here, with the result the state handed up
  if (state == 1) {
    stepCourseListState(kit, s);
  } else if (state == 2) {
    pages::timeOfDayControl(kit, kModeFreeRun, s.words);
    pages::timeOfDayDraw(kit, s.words);
  } else if (state == 3) {
    goOn = stepCourseTypeState(kit, kinds);
  } else if (state == 4) {
    goOn = stepCarState(kit, s, result);
  } else if (state == 5) {
    goOn = stepCourseState(kit, s, result);
  } else if (state == kStateLeave) {
    leaveAfterResults(kit);
  }
  writePool(kit.state(), row, s);
  if (!goOn) return result;
  if (state >= 6 && state < 0xB) return raceStart(kit, s);   // the game's Now Loading is the flow's loading screen
  return result;
}

}  // namespace kamata::ui::menu
