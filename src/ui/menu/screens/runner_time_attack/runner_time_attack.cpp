#include "ui/menu/screens/runner_time_attack/runner_time_attack.h"

#include "ui/menu/kit/ext/course_list.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/time_attack_page.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace pages = kit::ext::course_list;

namespace {

// 0x282D88 (the jal's address plus 8, from the disassembly: no walk reaches the Time Attack runner yet).
constexpr Site kCueHead = 0x282DDC, kCueSound = 0x282DEC, kFadeIn = 0x282E7C, kHint = 0x282EAC, kLayoutEntry = 0x282EB8, kListNav = 0x282EEC, kListConfirm = 0x282F3C, kFadeOutConfirm = 0x282F4C, kLayoutConfirm = 0x282F5C;
constexpr Site kListCancel = 0x282FB4, kEnterMode = 0x282FDC, kLayoutBack = 0x282FE8, kEnterStatus = 0x28300C, kLayoutCarDone = 0x2830B4, kMusicQuery = 0x283258, kMusicStart = 0x283268, kEnterLeave = 0x2832DC;
constexpr Site kLayoutLeave = 0;   // the leave's `0x250848` is not a `jal` in the disassembly (a tail call: the caller's site, unknown until a trace shows it)

constexpr std::uint32_t kRunnerGroup = 5, kModeTimeAttack = 2, kLaps = 3, kStateLeaveMain = 0xE, kStateLeave = 0x10;
constexpr std::uint32_t kCueSoundId = 0x22B;
constexpr int kCueCounter = 0x1E, kListReadyCounter = 0x78;
constexpr std::uint32_t kPrefixIntro = 0x1E2D144, kPrefixMode = 0x1E2D14C, kModeUnlockSecond = 0x1E2D1A1, kTypeFlag = 0x1E2D17E, kWonCars = 0x1E2D1C8 + 0x12;
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2;
constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858), kLeaveTo = blockIndex(0x1E30870), kToggleWord = blockIndex(0x1E30864), kHotWord = blockIndex(0x1E30824);

struct TimeAttackPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
  pages::CourseWords words;
};

// The number of course kinds the class page offers (as the free run's: 1, 2, or 3 once an extra-mode car is won).
int courseKinds(MenuKit& kit) {
  int kinds = 1;
  if (runner::slotByte(kit, kTypeFlag) > 1) kinds = 2;
  for (std::uint32_t k = 0; k < 8; ++k)
    if (static_cast<std::int8_t>(runner::slotByte(kit, kWonCars + k)) > 0) kinds = 3;
  return kinds;
}

MenuResult raceStart(MenuKit& kit, const TimeAttackPool& s) {
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.code = kRunnerGroup;
  result.payload[race_start::kCourse] = s.words.course;
  result.payload[race_start::kTimeOfDay] = s.words.timeOfDay;
  result.payload[race_start::kClass] = runner::prefixHalf(kit, kPrefixMode);
  result.payload[race_start::kRound] = 0;
  result.payload[race_start::kLaps] = kLaps;
  result.payload[race_start::kReverse] = s.words.reverse;
  result.payload[race_start::kCar] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car));
  result.payload[race_start::kPoints] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().points_to_unlock));
  result.payload[race_start::kMode] = kModeTimeAttack;
  result.payload[race_start::kVariant] = runner::prefixHalf(kit, kPrefixMode);
  return result;
}

// State 0: the class page (`0x282D88` case 0 with `0x280E38`).
void classPage(MenuKit& kit, int kinds) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  bool draw = true;
  if (subMode == kSubFadeIn) {
    const int faded = kit.fadeInStep(kFadeIn);
    if (faded == 1) {
      subMode = kSubChoose;
    } else if (faded == 2) {
      hintSet(kit, kHint, 2);
      kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutTimeAttack]);
      kit.word(kHotWord) = 0;
      kit.word(word::kSelV) = 0;
      kit.word(word::kTextId) = 2;
    }
  }
  if (subMode == kSubChoose) {
    bool setText = true;
    if (kit.listNav(kListNav, kinds, 0, 0, 0)) kit.word(kHotWord) = 0;
    else if (static_cast<int>(kit.word(kHotWord)) != kListReadyCounter) setText = false;
    if (setText) kit.word(word::kTextId) = kit.word(word::kSelV) + 2;
  }
  const bool confirm = subMode == kSubConfirm || (subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0);
  if (confirm) {
    if (!kit.fadeOutStep(kFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      kit.layoutBlock(kLayoutConfirm, kit.state().outside[outside_word::kLayoutTimeAttack]);
      runner::setPrefixHalf(kit, kPrefixMode, kit.word(word::kSelV));
      kit.word(word::kState) = 1;
      kit.word(word::kSelV) = 0;
      subMode = kSubFadeIn;
      kit.word(word::kCounter) = 0;
      kit.word(kHotWord) = 0;
    }
  }
  if (subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0) {
    if (runner::prefixWord(kit, kPrefixIntro) == 0) {
      subMode = kSubFadeIn;
      kit.enterScreen(kEnterMode, 0x1A, 4, 1);
      kit.layoutBlock(kLayoutBack, kit.state().outside[outside_word::kLayoutPage]);
      kit.word(word::kSelH) = runner::slotByte(kit, kModeUnlockSecond) == 0 ? 1u : 2u;
    } else {
      kit.enterScreen(kEnterStatus, 0x14, 3, 1);
      kit.word(word::kPrelude) = kPreludeHelpStrip;
    }
  }
  if (draw) kit::ext::timeAttackClassPage(kit, kinds);
}

// States 0xE and 0x10: the results hand back here.
void leaveAfterResults(MenuKit& kit, std::uint32_t state) {
  if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != 4) kit.sound(kMusicStart, SoundFn::MusicStart, {4, 0});
  if (state == kStateLeaveMain) {
    kit.word(word::kPrelude) = kPreludeProfileAndHelp;
    kit.word(word::kState) = 1;
    runner::setPrefixHalf(kit, kPrefixIntro, 1);
    kit.word(word::kSelV) = 0;
    kit.word(kToggleWord) = 0;
    kit.layoutBlock(kLayoutLeave, kit.state().outside[outside_word::kLayoutTimeAttack]);
    return;
  }
  kit.enterScreen(kEnterLeave, kit.word(kLeaveTo) == 0 ? 0x14 : 0x19, 3, 1);
  kit.word(word::kPrelude) = kPreludeHelpStrip;
}

}  // namespace

MenuResult stepRunnerTimeAttack(MenuKit& kit, std::size_t row) {
  TimeAttackPool s = readPool<TimeAttackPool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  if (state != 3) s.carEntered = 0;
  if (state != 4) s.cardEntered = 0;

  std::uint32_t& cue = kit.word(kCueCounterWord);
  ++cue;
  if (static_cast<int>(cue) == kCueCounter && state < 2) {
    kit.sound(kCueHead, SoundFn::Fn2A0898, {});
    kit.sound(kCueSound, SoundFn::SoundStart, {static_cast<std::int32_t>(kCueSoundId), 0xFFFF, 3});
  }

  MenuResult result;
  if (state == 0) {
    classPage(kit, courseKinds(kit));
  } else if (state == 1) {
    pages::courseListControl(kit, kModeTimeAttack, s.words);
    const std::size_t rankingsRow = static_cast<std::size_t>(findScreenByName("rankings"));
    result = screenRegistry()[rankingsRow].step(kit, rankingsRow);   // 0x2781A8: the track length and the rankings
    if (result.kind != MenuResultKind::Stay) {
      writePool(kit.state(), row, s);
      return result;
    }
    pages::courseListDraw(kit);
  } else if (state == 2) {
    pages::timeOfDayControl(kit, kModeTimeAttack, s.words);
    pages::timeOfDayDraw(kit, s.words);
  } else if (state == 3) {
    const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
    if (s.carEntered == 0) {
      SelectCarArgs args;
      args.mode = kModeTimeAttack;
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
    kit.layoutBlock(kLayoutCarDone, kit.state().outside[outside_word::kLayoutTimeAttack]);
    kit.word(word::kFlag) = 0;
    kit.word(word::kSelHPrev) = kit.word(word::kSelH);
    kit.word(word::kCounter) = 0;
  } else if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    if (s.cardEntered == 0) {
      SelectCourseArgs args;
      args.skipSite = 0x2830D0;
      args.mode = kModeTimeAttack;
      args.course = s.words.course;
      args.timeOfDay = s.words.timeOfDay;
      args.classId = runner::prefixHalf(kit, kPrefixMode);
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
  } else if (state == kStateLeaveMain || state == kStateLeave) {
    leaveAfterResults(kit, state);
  }
  writePool(kit.state(), row, s);
  if (state >= 5 && state < 0xB) return raceStart(kit, s);
  return result;
}

}  // namespace kamata::ui::menu
