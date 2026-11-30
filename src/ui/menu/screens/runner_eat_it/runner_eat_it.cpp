#include "ui/menu/screens/runner_eat_it/runner_eat_it.h"

#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly: no walk reaches the Eat It runner yet) -------------------------------------------------------------------------------------------------------------------
// 0x2839E0, the runner.
constexpr Site kCueHead = 0x283A28, kCueSound = 0x283A38, kLayoutEntry = 0x283A90, kLayoutCarDone = 0x283AF4, kMusicQuery = 0x283C28, kMusicStart = 0x283C3C, kEnterLeave = 0x283C68;
// 0x281FE0, the course page's control.
constexpr Site kHint = 0x282014, kFadeIn = 0x282028, kListConfirm = 0x282054, kFadeOutConfirm = 0x282064, kListCancel = 0x2820B0, kFadeOutCancel = 0x2820C0, kLayoutBack = 0x2820D8, kEnterMode = 0x2820E8;
// 0x282128, the course page.
constexpr Site kRuleColourA = 0x282164, kRuleColourB = 0x282170, kRuleTop = 0x282194, kRuleColourC = 0x28219C, kRuleColourD = 0x2821A8, kRuleBottom = 0x2821CC, kLetters = 0x282200;
constexpr Site kTitleWidth = 0x282224, kTitleColour = 0x282240, kTitleText = 0x282258, kBestColour = 0x282270, kBestSprite = 0x282290, kBarColour = 0x282298, kBarSprite = 0x2822B8, kBarSave = 0x2822C4, kBarGaugeA = 0x2822D4;
constexpr Site kBarFade = 0x2822F4, kBarWidth = 0x282304, kBarGaugeB = 0x28231C, kBarColourA = 0x282340, kBarSpriteWidth = 0x28235C, kBarColourB = 0x282364, kBarSpriteEnd = 0x282384, kBarRestore = 0x282390;
constexpr Site kLineColour[6] = {0x2823A0, 0x2823C8, 0x2823F0, 0x282418, 0x282440, 0x282468}, kLineText[6] = {0x2823B8, 0x2823E0, 0x282408, 0x282430, 0x282458, 0x282480};

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kLettersText = 0x334190, kLettersScale = 0x333800, kTitle = 0x32E300, kBarString = 0x32E310;
constexpr std::uint32_t kLineString[6] = {0x334198, 0x32E320, 0x32E330, 0x32E340, 0x3341A0, 0x3341A8};
constexpr int kLineX[6] = {0x108, 0x194, 0x108, 0x194, 0x108, 0x194}, kLineY[6] = {0xB3, 0xB3, 0xC5, 0xC5, 0xD7, 0xD7};
constexpr std::uint32_t kBestFlag = 0x1E2D19F, kModeUnlockSecond = 0x1E2D1A1, kModeUnlockFifth = 0x1E2D1A5;
constexpr std::uint32_t kRunnerGroup = 5, kModeEatIt = 5, kCourse = 2, kLaps = 3, kStateLeave = 0x10;
constexpr std::uint32_t kCueSoundId = 0x233;
constexpr int kCueCounter = 0x14, kFadeSteps = 0x12;
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2, kSubCancel = 3;
constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858), kLeaveTo = blockIndex(0x1E30870);

struct EatItPool {
  std::uint32_t carEntered = 0;
  std::uint32_t cardEntered = 0;
};

// 0x281FE0.
void coursePageControl(MenuKit& kit) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (subMode == kSubFadeIn) {
    hintSet(kit, kHint, 0xC);
    kit.word(word::kTextId) = 1;
    kit.word(word::kTimer20) = kFadeSteps;
    kit.word(word::kCounter) = kFadeSteps;
    if (kit.fadeInStep(kFadeIn) == 1) subMode = kSubChoose;
  }
  if (subMode == kSubConfirm || (subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      subMode = kSubFadeIn;
      ++kit.word(word::kState);
      kit.word(word::kFlag) = 0;
      kit.word(word::kSelVPrev) = 0;   // 0x24D368
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      kit.word(word::kSelHPrev) = 0;
    }
  }
  if (subMode == kSubCancel || (subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutCancel)) {
      subMode = kSubCancel;
    } else {
      kit.word(word::kState) = 0;
      subMode = kSubFadeIn;
      kit.layoutBlock(kLayoutBack, kit.state().outside[outside_word::kLayoutPage]);
      kit.enterScreen(kEnterMode, 0x1A, 4, 1);
      kit.word(word::kSelH) = runner::slotByte(kit, kModeUnlockSecond) + runner::slotByte(kit, kModeUnlockFifth) + 3;
    }
  }
}

// 0x282128.
void coursePageDraw(MenuKit& kit) {
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  ++kit.word(word::kTimer20);
  const int step = static_cast<std::int32_t>(counter);
  std::uint32_t a = kit.colour(kRuleColourA, 0xF3);
  std::uint32_t b = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleTop, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  a = kit.colour(kRuleColourC, 0xF3);
  b = kit.colour(kRuleColourD, 0xF3);
  gradientLine(kit, kRuleBottom, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);
  letters3d(kit, kLetters, exeText(kLettersText), 0xB300, 290.0f, 131.0f, kit.exeReal(kLettersScale));
  const std::uint32_t title = u1b::bufferText(kit.context().frame, kTitle);
  const int width = kit.textWidth(kTitleWidth, 6, title);
  std::uint32_t colour = kit.colour(kTitleColour, 0xF8);
  kit.text(kTitleText, 6, 100 - width / 2, 0x90, title, colour);
  if (runner::slotByte(kit, kBestFlag) != 0) {
    colour = kit.colour(kBestColour, 0xFB);
    kit.sprite(kBestSprite, 0x45, 0xA6, 0x8C, 0xFFFFFF, 1, colour);
  }
  colour = kit.colour(kBarColour, 0xFB);
  kit.sprite(kBarSprite, 0x5F, 0x1C, 0x8E, 0xFFFFFF, 1, colour);
  kit.colourSave(kBarSave, 0, 0xFB);
  kit.colourFade(kBarFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kBarGaugeA, step, kFadeSteps, 0x7F)));
  const int barWidth = kit.textWidth(kBarWidth, 6, exeText(kBarString));
  const int grow = static_cast<int>(kit.gauge(kBarGaugeB, step, kFadeSteps, barWidth / 2));
  colour = kit.colour(kBarColourA, 0xFB);
  kit.spriteWidth(kBarSpriteWidth, 0x52, 0x5A - grow, 0x8C, grow * 2 + 0xC, colour);
  colour = kit.colour(kBarColourB, 0xFB);
  kit.sprite(kBarSpriteEnd, 0x56, grow + 0x66, 0x8C, 0xFFFFFF, 1, colour);
  kit.colourRestore(kBarRestore, 0, 0xFB);
  for (int i = 0; i < 6; ++i) {
    colour = kit.colour(kLineColour[i], 0xFB);
    kit.text(kLineText[i], 6, kLineX[i], kLineY[i], exeText(kLineString[i]), colour);
  }
  kit::ext::coursePictures(kit, 2, -1, -1, -1, 0);
}

MenuResult raceStart(MenuKit& kit) {
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.code = kRunnerGroup;
  result.payload[race_start::kCourse] = kCourse;   // 0x1DBFCF8 = 2 (state 1), the time of day and direction 0
  result.payload[race_start::kTimeOfDay] = 0;
  result.payload[race_start::kClass] = 4;          // 0x1DBFCEC
  result.payload[race_start::kRound] = 0;
  result.payload[race_start::kLaps] = kLaps;
  result.payload[race_start::kReverse] = 0;
  result.payload[race_start::kCar] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car));
  result.payload[race_start::kPoints] = static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().points_to_unlock));
  result.payload[race_start::kMode] = kModeEatIt;
  result.payload[race_start::kVariant] = runner::prefixHalf(kit, 0x1E2D14C);
  return result;
}

}  // namespace

MenuResult stepRunnerEatIt(MenuKit& kit, std::size_t row) {
  EatItPool s = readPool<EatItPool>(kit.state(), row);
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
  if (state == 1) {   // the mode word is the runner's (5); the course is 2
    kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutEatIt]);
    ++state;
  }
  if (state == 2) {
    coursePageControl(kit);
    coursePageDraw(kit);
  } else if (state == 3) {
    const std::size_t carRow = static_cast<std::size_t>(findScreenByName("select_car"));
    if (s.carEntered == 0) {
      SelectCarArgs args;
      args.mode = kModeEatIt;
      args.course = kCourse;
      enterSelectCar(kit, carRow, args);
      s.carEntered = 1;
    }
    result = stepSelectCar(kit, carRow);
    if (result.kind != MenuResultKind::Stay || kit.word(word::kFlag) != 0xB) {
      writePool(kit.state(), row, s);
      return result;
    }
    kit.layoutBlock(kLayoutCarDone, kit.state().outside[outside_word::kLayoutEatIt]);
    kit.word(word::kFlag) = 0;
    kit.word(word::kSelHPrev) = kit.word(word::kSelH);
    kit.word(word::kCounter) = 0;
  } else if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    if (s.cardEntered == 0) {
      SelectCourseArgs args;
      args.skipSite = 0x283B10;
      args.mode = kModeEatIt;
      args.course = kCourse;
      args.classId = 4;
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
  if (state >= 5 && state < 0xB) return raceStart(kit);
  return result;
}

}  // namespace kamata::ui::menu
