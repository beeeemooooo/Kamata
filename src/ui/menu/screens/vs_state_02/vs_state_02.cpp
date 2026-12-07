#include "ui/menu/screens/vs_state_02/vs_state_02.h"

#include <algorithm>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

namespace {

// ---- The sites (the trace's `ra`, probe p5, and the disassembly of `0x2B2250`) ------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kCourseNav = 0x2B23A0, kCourseConfirm = 0x2B25DC, kCourseCancel = 0x2B2624;
constexpr Site kTimeNav = 0x2B27DC, kTimeConfirm = 0x2B2904, kTimeCancel = 0x2B2954;
constexpr Site kPictureSaveA = 0x2B29E0, kPictureSaveB = 0x2B29F4, kPictureGaugeA = 0x2B2A0C, kPictureFadeA = 0x2B2A24, kPictureGaugeB = 0x2B2A38, kPictureFadeB = 0x2B2A50;
constexpr Site kPictureColour = 0x2B2A78, kPictureSprite = 0x2B2A98, kCaptionColour = 0x2B2B18, kCaptionText = 0x2B2B30, kPictureRestoreB = 0x2B2B3C, kPictureRestoreA = 0x2B2B48;
constexpr Site kTimeSave = 0x2B2BDC, kTimeGauge = 0x2B2BEC, kTimeFade = 0x2B2C0C, kTimeLetters = 0x2B2C24, kTimeRestore = 0x2B2C30;
constexpr vs::ArrowSites kCourseArrows{0x2B2C60, 0x2B2C78, 0x2B2C8C, 0x2B2CA4}, kTimeArrows{0x2B2CF8, 0x2B2D10, 0x2B2D24, 0x2B2D3C};
constexpr Site kNameSave = 0x2B2D60, kNameGauge = 0x2B2D74, kNameFade = 0x2B2D94, kNameColour = 0x2B2D9C, kNameSprite = 0x2B2DBC, kNameRestore = 0x2B2DE8;

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x3346D8, kSubText = 0x3346E0, kCaptionString = 0x3346E8;   // the executable's strings
constexpr std::uint32_t kAllowedTimes = 0x3142D0, kAllowedCourses = 0x3142E8, kTimeNames = 0x3142F0, kCaptionWidths = 0x314300, kTimeScale = 0x333A30;
constexpr std::uint32_t kStepStart = 0, kStepWait = 1, kStepCourse = 2, kStepSlide = 3, kStepTime = 4, kStepNext = 5, kStepBack = 6;   // the page's steps (the state's step byte)
constexpr int kCourses = 14, kCoursePage = 7, kSteps = 0x12, kCounterMax = 0x24, kInfoTime = 0x78;
constexpr std::uint32_t kNextRules = 3, kPrevRules = 1;

int halfOf(const vs::Pool& pool, std::uint32_t address) { return vs::signedHalfAt(pool, address); }
int signedByte(const vs::Pool& pool, std::uint32_t address) { return vs::signedByteAt(pool, address); }

// The picture's drop is a halfword of its word (the game loads it with `lh` and stores it with `sh`: the word's upper half stays 0).
class HalfWord {
 public:
  explicit HalfWord(std::uint32_t& word) : word_(word) {}
  operator int() const { return static_cast<std::int16_t>(word_ & 0xFFFF); }
  HalfWord& operator=(int value) {
    word_ = (word_ & 0xFFFF0000u) | static_cast<std::uint16_t>(value);
    return *this;
  }
  HalfWord& operator--() { return *this = static_cast<int>(*this) - 1; }
 private:
  std::uint32_t& word_;
};

// The page's words: the course with its direction (0 to 13: the course is `% 7`), the time of day, the picture's drop and the information line's counter.
struct Words {
  std::int32_t& course;
  std::int32_t& time;
  HalfWord drop;
  std::int32_t& info;
};
Words wordsOf(vs::Pool& pool) {
  const auto at = [&](std::size_t index) -> std::int32_t& { return reinterpret_cast<std::int32_t&>(vs::frameWord(pool, index)); };
  return {at(vs::frame_word::kCourse), at(vs::frame_word::kTime), HalfWord(vs::frameWord(pool, vs::frame_word::kDrop)), at(vs::frame_word::kInfoTimer)};
}

bool courseAllowed(const MenuKit& kit, int course) { return kit.exeByte(kAllowedCourses + static_cast<std::uint32_t>(course % kCoursePage)) == 1; }
bool timeAllowed(const MenuKit& kit, const Words& w) { return kit.exeByte(kAllowedTimes + static_cast<std::uint32_t>(w.time + (w.course % kCoursePage) * 3)) == 1; }

// One step of the course list (the cursor moves with the pad's left and right; the game skips the courses the class rules do not offer and, in the plain rules, the two with no reverse).
void moveCourse(vs::Pool& pool, Words& w, MenuKit& kit, bool left) {
  const int step = left ? -1 : 1;
  const auto wrap = [&] {
    w.course += step;
    if (left && w.course < 0) w.course = kCourses - 1;
    if (!left && w.course > kCourses - 1) w.course = 0;
  };
  wrap();
  if (vs::classRules(pool)) {
    while (!courseAllowed(kit, w.course)) wrap();
  } else if (w.course % kCoursePage == 3 || w.course % kCoursePage == 5) {
    w.course += step;
  }
  vs::lightArrow(pool, left);
  w.time = 0;
  vs::setHalf(pool, vs::kPageCounter, 0);
}

// The step of the time list (only the times the course offers, `0x3142D0`).
void moveTime(vs::Pool& pool, Words& w, MenuKit& kit, bool left) {
  const int step = left ? -1 : 1;
  do {
    w.time += step;
    if (left && w.time < 0) w.time = 2;
    if (!left && w.time > 2) w.time = 0;
  } while (!timeAllowed(kit, w));
  vs::lightArrow(pool, left);
  vs::setHalf(pool, vs::kPageCounter2, 0);
}

// ---- The page's steps, one function each (the byte `0x1E4982A`) ------------------------------------------------------------------------------------------------------------------------------------------------
void stepStart(vs::Pool& pool, Words& w) {
  const bool cars = vs::classRules(pool);
  w.course = signedByte(pool, cars ? vs::kClassCourse : vs::kPlainCourse);
  w.time = signedByte(pool, cars ? vs::kClassTime : vs::kPlainTime);
  vs::setByte(pool, vs::kStep, kStepWait);
  vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  vs::setHalf(pool, vs::kPageCounter, 0);
  vs::setHalf(pool, vs::kPageCounter2, 0);
  vs::setByte(pool, vs::kStripSet, 0);
  w.drop = 0;
}

void stepWait(vs::Pool& pool, Words& w) {
  vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  vs::setHalf(pool, vs::kPageCounter, 0);
  vs::setByte(pool, vs::kStripSet, 0);
  if (halfOf(pool, vs::kStripCounter) > 0x23) {
    w.drop = 0;
    vs::setByte(pool, vs::kStep, kStepCourse);
  }
}

void stepCourse(MenuKit& kit, vs::Pool& pool, Words& w) {
  kit.word(word::kSelH) = 1;
  if (kit.listNav(kCourseNav, 3, 1, 0, 0)) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    if (kit.word(word::kSelH) == 0) moveCourse(pool, w, kit, true);
    else if (kit.word(word::kSelH) == 2) moveCourse(pool, w, kit, false);
  } else if (kit.listConfirm(kCourseConfirm, 0) != 0) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    vs::setByte(pool, vs::kStripSet, 0);
    vs::setByte(pool, vs::classRules(pool) ? vs::kClassCourse : vs::kPlainCourse, static_cast<std::uint8_t>(w.course));
    vs::setByte(pool, vs::kStep, kStepSlide);
  } else if (kit.listCancel(kCourseCancel, 0) != 0) {
    vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
    vs::setByte(pool, vs::kStep, kStepBack);
  }
}

void stepSlide(MenuKit& kit, vs::Pool& pool, Words& w) {
  --w.drop;
  vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  if (w.drop > (w.course < kCoursePage ? -0xB : -0x15)) return;
  vs::setByte(pool, vs::kStep, kStepTime);
  while (!timeAllowed(kit, w)) {
    ++w.time;
    if (w.time > 2) w.time = 0;
  }
}

void stepTime(MenuKit& kit, vs::Pool& pool, Words& w) {
  vs::setHalf(pool, vs::kPageCounter2, static_cast<std::uint16_t>(std::min(halfOf(pool, vs::kPageCounter2) + 1, kSteps)));
  const std::int32_t timer = w.info + 1;
  vs::setByte(pool, vs::kBackdrop, static_cast<std::uint8_t>(w.info < kInfoTime ? vs::kBackdropTimeInfo : w.time + vs::kBackdropTimeFirst));
  kit.word(word::kSelH) = 1;
  w.info = timer;
  const bool fixed = w.course % kCoursePage == 6;   // the last course has one time only
  if (fixed || !kit.listNav(kTimeNav, 3, 1, 0, 0)) {
    if (kit.listConfirm(kTimeConfirm, 0) != 0) {
      vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
      vs::setByte(pool, vs::classRules(pool) ? vs::kClassTime : vs::kPlainTime, static_cast<std::uint8_t>(w.time));
      vs::setByte(pool, vs::kStep, kStepNext);
      w.info = 0;
    } else if (kit.listCancel(kTimeCancel, 0) != 0) {
      vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
      vs::setByte(pool, vs::kStep, kStepWait);
      w.info = 0;
    }
  } else if (kit.word(word::kSelH) == 0) {
    moveTime(pool, w, kit, true);
  } else if (kit.word(word::kSelH) == 2) {
    moveTime(pool, w, kit, false);
  }
}

// The last two steps leave the page: on to the next rule page, or back to the first.
void leave(vs::Pool& pool, MenuResult& result, std::uint32_t nextState) {
  vs::setByte(pool, vs::kNextState, static_cast<std::uint8_t>(nextState));
  vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  result.code = vs::kNext;
}

// The page's steps; the answer says whether the tick ends here with the handler's return.
bool runStep(MenuKit& kit, vs::Pool& pool, Words& w, MenuResult& result) {
  if (halfOf(pool, vs::kPageCounter) > kSteps) {
    vs::setByte(pool, vs::kBackdrop, static_cast<std::uint8_t>(w.course + (vs::classRules(pool) ? vs::kBackdropCourseClass : vs::kBackdropCoursePlain)));
    vs::setByte(pool, vs::kStripSet, 1);
  }
  switch (vs::byteAt(pool, vs::kStep)) {
    case kStepStart: stepStart(pool, w); break;
    case kStepWait: stepWait(pool, w); break;
    case kStepCourse: stepCourse(kit, pool, w); break;
    case kStepSlide: stepSlide(kit, pool, w); break;
    case kStepTime: stepTime(kit, pool, w); break;
    case kStepNext: leave(pool, result, kNextRules); return true;
    case kStepBack: leave(pool, result, kPrevRules); return true;
    default: break;
  }
  return false;
}

// The course's picture, its name and (past the first page of courses) its caption, faded in by the counter.
void drawPicture(MenuKit& kit, vs::Pool& pool, const Words& w) {
  const int counter = halfOf(pool, vs::kPageCounter);
  kit.colourSave(kPictureSaveA, 0, 0xFB);
  kit.colourSave(kPictureSaveB, 1, 0xF8);
  kit.colourFade(kPictureFadeA, 0xFB, static_cast<int>(127.0f - kit.gauge(kPictureGaugeA, counter - kSteps, kSteps, 0x7F)));
  kit.colourFade(kPictureFadeB, 0xF8, static_cast<int>(127.0f - kit.gauge(kPictureGaugeB, counter - kSteps, kSteps, 0x7F)));
  const int page = w.course % kCoursePage;
  kit.sprite(kPictureSprite, page + 0xD3, 0, w.drop - 0x12, 0xFFFFFF, 1, kit.colour(kPictureColour, 0xFB));
  // (`0x258350(0x15)`: the packet writer sends the picture's texture again, not logged)
  if (w.course >= kCoursePage) {
    const std::int32_t width = static_cast<std::int16_t>(kit.exeHalf(kCaptionWidths + 2 * static_cast<std::uint32_t>(w.course - kCoursePage)));
    const int y = w.drop + (page != 4 ? 0xD6 : 0xD3);
    kit.text(kCaptionText, 1, ((width + (width < 0 ? 1 : 0)) >> 1) + 0xD2, y, exeText(kCaptionString), kit.colour(kCaptionColour, 0xF8));
  }
  kit.colourRestore(kPictureRestoreB, 1, 0xF8);
  kit.colourRestore(kPictureRestoreA, 0, 0xFB);
}

}  // namespace

// 0x2B2250: the second page, the course and its time of day (`0x1E4982A`: 0 set-up, 1 the slide in, 2 the course, 3 the picture's drop, 4 the time, 5 on to the next page, 6 back to the first).
MenuResult stepVsState02(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::Pool& pool = vs::poolOf(kit.state());
  Words w = wordsOf(pool);
  MenuResult result;
  if (runStep(kit, pool, w, result)) return result;

  vs::slotPanel(kit, pool, kTitleText, 0xFB, kSubText, 0xF8);
  if (halfOf(pool, vs::kPageCounter) > kSteps) drawPicture(kit, pool, w);
  const std::uint8_t step = vs::byteAt(pool, vs::kStep);
  if (step == kStepTime && halfOf(pool, vs::kPageCounter2) > 0) {
    kit.colourSave(kTimeSave, 3, 0xF3);
    kit.colourFade(kTimeFade, 0xF3, static_cast<int>(127.0f - kit.gauge(kTimeGauge, halfOf(pool, vs::kPageCounter2), kSteps, 0x7F)));
    letters3d(kit, kTimeLetters, exeText(kit.exeWord(kTimeNames + 4 * static_cast<std::uint32_t>(w.time))), 0xB300, 330.0f, 234.0f, kit.exeReal(kTimeScale), true);
    kit.colourRestore(kTimeRestore, 3, 0xF3);
  }
  if (step == kStepCourse) vs::arrowPair(kit, pool, 0x23, 0x25D, 0xC3, kCourseArrows);
  if (step == kStepTime) {
    if (w.course % kCoursePage == 6) vs::setByte(pool, vs::kStripSet, 0xC);
    else vs::arrowPair(kit, pool, 0xBC, 0x1BC, 0xDF, kTimeArrows);
  }
  // The course's name, under the strip.
  kit.colourSave(kNameSave, 2, 0xFB);
  kit.colourFade(kNameFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kNameGauge, halfOf(pool, vs::kPageCounter), kSteps, 0x7F)));
  kit.sprite(kNameSprite, 0xCD, 0, -0x12, 0xFFFFFF, 1, kit.colour(kNameColour, 0xFB));
  kit.colourRestore(kNameRestore, 2, 0xFB);
  vs::setHalf(pool, vs::kPageCounter, static_cast<std::uint16_t>(halfOf(pool, vs::kPageCounter) + 1));
  if (halfOf(pool, vs::kPageCounter) > kCounterMax) vs::setHalf(pool, vs::kPageCounter, kCounterMax);
  return result;
}

}  // namespace kamata::ui::menu
