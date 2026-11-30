#include "ui/menu/screens/runner_free_run/runner_free_run.h"

#include "ui/menu/kit/ext/course_list.h"
#include "ui/menu/kit/ext/course_type_page.h"
#include "ui/menu/kit/ext/runner_support.h"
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

constexpr std::uint32_t kRunnerGroup = 5, kModeFreeRun = 3;
constexpr std::uint32_t kStateLeave = 0xE;
constexpr std::uint32_t kCueSoundId = 0x22F;
constexpr int kCueCounter = 0x3C;
constexpr std::uint32_t kLayoutDefaultSelection = 3;
constexpr std::uint32_t kPrefixIntro = 0x1E2D144, kModeUnlockSecond = 0x1E2D1A1, kTypeFlag = 0x1E2D17E, kWonCars = 0x1E2D1C8 + 0x12;
constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858), kLeaveTo = blockIndex(0x1E30870);

struct FreeRunPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
  pages::CourseWords words;
};

// The number of course kinds the type page offers: 1, 2 once the record has the second flag, 3 once it has won one of the cars won in the extra modes.
std::uint32_t courseKinds(MenuKit& kit) {
  std::uint32_t kinds = 1;
  if (runner::slotByte(kit, kTypeFlag) > 1) kinds = 2;
  for (std::uint32_t k = 0; k < 8; ++k)
    if (static_cast<std::int8_t>(runner::slotByte(kit, kWonCars + k)) > 0) kinds = 3;
  return kinds;
}

MenuResult raceStart(MenuKit& kit, const FreeRunPool& s) {
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.code = kRunnerGroup;
  result.payload[race_start::kCourse] = s.words.course;
  result.payload[race_start::kTimeOfDay] = s.words.timeOfDay;
  result.payload[race_start::kClass] = 0;
  result.payload[race_start::kRound] = 0;
  result.payload[race_start::kLaps] = 0;
  result.payload[race_start::kReverse] = s.words.reverse;
  result.payload[race_start::kCar] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car));
  result.payload[race_start::kPoints] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().points_to_unlock));
  result.payload[race_start::kMode] = kModeFreeRun;
  result.payload[race_start::kVariant] = runner::prefixHalf(kit, 0x1E2D14C);
  return result;
}

// State 0xE: the results hand back here (the loader is done at once, D1724; the music goes back to track 4 unless it is playing).
void leaveAfterResults(MenuKit& kit) {
  if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != 4) kit.sound(kMusicStart, SoundFn::MusicStart, {4, 0});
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

}  // namespace

MenuResult stepRunnerFreeRun(MenuKit& kit, std::size_t row) {
  FreeRunPool s = readPool<FreeRunPool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  if (state != 4) s.carEntered = 0;
  if (state != 5) s.cardEntered = 0;

  std::uint32_t& cue = kit.word(kCueCounterWord);
  ++cue;
  if (static_cast<int>(cue) == kCueCounter && state < 3) {
    kit.sound(kCueHead, SoundFn::Fn2A0898, {});
    kit.sound(kCueSound, SoundFn::SoundStart, {static_cast<std::int32_t>(kCueSoundId), 0xFFFF, 3});
  }
  const std::uint32_t kinds = courseKinds(kit);

  MenuResult result;
  if (state == 0) {
    kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutFreeRun]);
    ++state;
  }
  if (state == 1) {
    pages::courseListControl(kit, kModeFreeRun, s.words);
    pages::courseLengthText(kit);
    pages::courseListDraw(kit);
    if (state == 0) {   // the list was cancelled: back to the mode list (or the status report when the entry is new)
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
  } else if (state == 2) {
    pages::timeOfDayControl(kit, kModeFreeRun, s.words);
    pages::timeOfDayDraw(kit, s.words);
  } else if (state == 3) {
    kit::ext::courseTypeControl(kit, static_cast<int>(kinds));
    kit::ext::courseTypeDraw(kit, static_cast<int>(kinds));
    if (kit.word(word::kSubMode) == 0) {
      kit.word(word::kTextId) = 0x14;
    } else {
      if (kit.word(word::kCounter) != 0x78 && kit.word(word::kSelV) == 0 && kit.word(word::kTextId) < 0x15) {
        writePool(kit.state(), row, s);
        return result;
      }
      kit.word(word::kTextId) = kit.word(word::kSelV) + 0x15;
    }
  } else if (state == 4) {
    const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
    if (s.carEntered == 0) {
      SelectCarArgs args;
      args.mode = kModeFreeRun;
      args.course = s.words.course;
      args.reverse = s.words.reverse;
      enterSelectCar(kit, carRow, args);
      s.carEntered = 1;
    }
    result = stepSelectCar(kit, carRow);
    if (result.kind != MenuResultKind::Stay || kit.word(word::kFlag) != 0xB) {
      writePool(kit.state(), row, s);
      return result;
    }
    kit.layoutBlock(kLayoutCarDone, kit.state().outside[outside_word::kLayoutFreeRun]);
    kit.word(word::kFlag) = 0;
    kit.word(word::kSelHPrev) = kit.word(word::kSelH);
    kit.word(word::kCounter) = 0;
  } else if (state == 5) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    if (s.cardEntered == 0) {
      SelectCourseArgs args;
      args.skipSite = 0x283544;
      args.mode = kModeFreeRun;
      args.course = s.words.course;
      args.timeOfDay = s.words.timeOfDay;
      args.reverse = s.words.reverse;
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
    leaveAfterResults(kit);
  }
  writePool(kit.state(), row, s);
  if (state >= 6 && state < 0xB) return raceStart(kit, s);   // the game's Now Loading is the flow's loading screen
  return result;
}

}  // namespace kamata::ui::menu
