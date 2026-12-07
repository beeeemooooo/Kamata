#include "ui/menu/kit/ext/course_list.h"

#include <array>
#include <cstring>

#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/word_cast.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu::kit::ext::course_list {

namespace {

namespace u1b = kit::ext::u1b;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCourseFlags = 0x1E2D1A8, kCourseCount = 0x1E2D1B6;   // the record's course_unlocked[14] and its count
constexpr std::uint32_t kCourseTable = 0x30527A, kCourseStride = 0x24;        // per course: the number of time-of-day choices, then their ids (the course names follow at 0x305268 - 0x12 ...)
constexpr std::uint32_t kCourseNames = 0x305268, kCourseLengths = 0x30527E;    // names (0x24 each) and the length halfword of each course (halfword stride 0x12)
constexpr std::uint32_t kLengthFormat = 0x32D970, kListTitle = 0x32D960, kTimeTitle = 0x32DA48, kNameFormat = 0x3340C0;
constexpr std::size_t kToggleWord = blockIndex(0x1E30864), kLettersModelWord = blockIndex(0x1E30880);
constexpr std::uint32_t kCourseSlots = 0x1E30798;   // the course file's texture slots (4 bytes each)
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2, kSubCancel = 3;
constexpr int kFadeSteps = 0x12;

using cast::asInt;
using cast::asWord;
std::uint32_t bitsOf(float v) {
  std::uint32_t bits;
  std::memcpy(&bits, &v, sizeof bits);
  return bits;
}

// The courses the record has unlocked, in order (the game's stack list of 14 words, zero where unused).
std::array<int, 16> unlocked(MenuKit& kit) { return unlockedCourses(runner::SlotBytes(kit)); }

void resetSelections(MenuKit& kit) {   // 0x24D368
  kit.word(word::kSelVPrev) = 0;
  kit.word(word::kSelH) = 0;
  kit.word(word::kSelV) = 0;
  kit.word(word::kSelHPrev) = 0;
}

std::uint32_t courseByte(MenuKit& kit, std::uint32_t course, std::uint32_t offset) { return kit.exeByte(kCourseTable + course * kCourseStride + offset); }

// ---- 0x279D10 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kListHint = 0x279D90, kListFadeIn = 0x279DC0, kListNavCount = 0x279E10, kListNavFour = 0x279E64, kListConfirm = 0x279EA4, kListFadeOutConfirm = 0x279EB4, kListCancel = 0x279F54, kListFadeOutCancel = 0x279F64;
// ---- 0x279FA0 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kTimeHint = 0x27A008, kTimeFadeIn = 0x27A01C, kTimeNav = 0x27A080, kTimeConfirm = 0x27A0C0, kTimeFadeOutConfirm = 0x27A0D0, kTimeCancel = 0x27A158, kTimeFadeOutCancel = 0x27A168;
// ---- 0x2796C8 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kLengthColour = 0x279788, kLengthText = 0x2797A0;
// ---- 0x277D60 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kBandColourA = 0x277E0C, kBandColourB = 0x277E1C, kBandTop = 0x277E44, kBandColourC = 0x277E4C, kBandColourD = 0x277E58, kBandBottom = 0x277E7C;
constexpr Site kPicGaugeA = 0x277E8C, kPicHelperA = 0x277EBC, kPicSendA = 0x277EF8, kPicGaugeB = 0x277F10, kPicHelperB = 0x277F40, kPicSendB = 0x277F80;
constexpr Site kMarkSaveA = 0x277FB0, kMarkGaugeA = 0x277FC0, kMarkFadeA = 0x277FD8, kMarkColourA = 0x277FE0, kMarkSpriteA = 0x278000, kMarkRestoreA = 0x27800C;
constexpr Site kMarkSaveB = 0x278034, kMarkGaugeB = 0x278044, kMarkFadeB = 0x27805C, kMarkColourB = 0x278064, kMarkSpriteB = 0x278084, kMarkRestoreB = 0x278090;
constexpr Site kListTitleColour = 0x27809C, kListTitleText = 0x2780BC, kClipHelper = 0x2780C4;
constexpr std::uint32_t kClipPacket = 0x277778;

// The row drawer's sites (0x276AB8: the jal's address plus 8, in address order; every logged call). The cases' blocks are laid out by the compiler, so a case takes its calls from a range (`R_*` below).
constexpr Site kRow[115] = {
    0x276B44, 0x276B90, 0x276BB0, 0x276C14, 0x276C2C, 0x276C50, 0x276C60, 0x276C80, 0x276CA4, 0x276CC0, 0x276CC8, 0x276CE8, 0x276CF4, 0x276D08, 0x276D2C, 0x276D38, 0x276D48, 0x276D60, 0x276D68, 0x276D80,
    0x276D88, 0x276DA8, 0x276DB8, 0x276DCC, 0x276DEC, 0x276DF4, 0x276E0C, 0x276E14, 0x276E34, 0x276E6C, 0x276E80, 0x276E98, 0x276EA8, 0x276EC0, 0x276F00, 0x276F18, 0x276F20, 0x276F40, 0x276F4C, 0x276F68,
    0x276FAC, 0x276FC8, 0x276FE8, 0x276FF8, 0x277010, 0x277034, 0x277050, 0x277058, 0x277078, 0x277084, 0x277090, 0x2770A0, 0x2770B8, 0x2770C8, 0x2770E4, 0x27712C, 0x27714C, 0x27715C, 0x27717C, 0x277188,
    0x277190, 0x2771A8, 0x27720C, 0x277274, 0x277298, 0x2772B0, 0x2772BC, 0x2772DC, 0x27731C, 0x277334, 0x27733C, 0x27735C, 0x277368, 0x277374, 0x277390, 0x2773B0, 0x2773C0, 0x2773D8, 0x2773E4, 0x277410,
    0x277428, 0x277460, 0x277478, 0x277498, 0x2774A8, 0x2774C8, 0x2774EC, 0x277508, 0x277510, 0x277530, 0x27753C, 0x277550, 0x277574, 0x277584, 0x27759C, 0x2775A4, 0x2775C4, 0x2775D8, 0x277610, 0x277630,
    0x277638, 0x277650, 0x277658, 0x277678, 0x277688, 0x2776A4, 0x2776AC, 0x2776CC, 0x2776DC, 0x2776F4, 0x2776FC, 0x277714, 0x27771C, 0x27773C, 0x277748};
constexpr int kBarLeft = 100, kBarEnd = 0x70;

}  // namespace

// ---- 0x279D10 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
std::array<int, 16> unlockedCourses(const runner::SlotBytes& slot) {
  std::array<int, 16> list{};
  int n = 0;
  for (int k = 0; k < 14; ++k)
    if (slot.at(kCourseFlags + static_cast<std::uint32_t>(k)) != 0) list[static_cast<std::size_t>(n++)] = k;
  return list;
}

void courseListControl(MenuKit& kit, std::uint32_t mode, CourseWords& words) {
  const std::array<int, 16> list = unlocked(kit);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selection = kit.word(word::kSelV);
  const int count = static_cast<int>(runner::slotByte(kit, kCourseCount));
  hintSet(kit, kListHint, 2);
  kit.word(word::kTextId) = asWord(list[selection < 16 ? selection : 0] + 2);
  if (subMode == kSubFadeIn) {
    kit.word(word::kTimer20) = kFadeSteps;
    counter = kFadeSteps;
    if (kit.fadeInStep(kListFadeIn) == 1) subMode = kSubChoose;
  }
  if (subMode == kSubChoose) {
    if (asInt(counter) < kFadeSteps || !kit.listNav(kListNavCount, count, 0, 0, 0)) {
      if (asInt(kit.word(word::kTimer20)) > 0x11 && mode == 2 && kit.listNav(kListNavFour, 4, 1, 0, 10)) kit.word(word::kTimer20) = 0;
    } else {
      counter = 0;
      kit.word(kToggleWord) = kit.word(kToggleWord) == 0 ? 1u : 0u;
    }
  }
  if (subMode == kSubConfirm || (asInt(counter) > 0x11 && subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kListFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      const int course = list[selection < 16 ? selection : 0];
      words.reverse = asWord(course / 7);
      words.course = asWord(course % 7);
      kit.word(word::kState) = 2;
      kit.word(word::kSelHPrev) = 0;
      kit.word(word::kFlag) = 0;
      subMode = kSubFadeIn;
      counter = 0;
      kit.word(word::kTimer20) = 0;
      kit.word(word::kTimer24) = 0;
      kit.word(word::kSelH) = 0;
    }
  }
  if (subMode == kSubCancel || (asInt(counter) > 0x11 && subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kListFadeOutCancel)) {
      subMode = kSubCancel;
    } else {
      subMode = kSubFadeIn;
      counter = 0;
      kit.word(word::kTimer20) = 0;
      kit.word(word::kTimer24) = 0;
      kit.word(word::kState) = 0;
      kit.word(word::kFlag) = 0;
    }
  }
}

// ---- 0x2796C8 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void courseLengthText(MenuKit& kit) {
  const std::array<int, 16> list = unlocked(kit);
  const std::uint32_t selection = kit.word(word::kSelV);
  const int course = list[selection < 16 ? selection : 0] % 7;
  const std::int16_t length = static_cast<std::int16_t>(kit.exeHalf(kCourseLengths + static_cast<std::uint32_t>(course) * kCourseStride));
  const std::uint32_t text = u1b::bufferText(kit.context().frame, kLengthFormat, {u1b::FormatArg::number(length / 1000), u1b::FormatArg::number(length % 1000)});
  const std::uint32_t colour = kit.colour(kLengthColour, 0xFB);
  kit.text(kLengthText, 7, 0x109, 0xCA, text, colour);
}

// ---- 0x276AB8 (the row drawer) ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
namespace {

// What the row drawer of one tick knows: the row's text and the selection's movement (`above`: the previous selection is the row above, with the wrap), the slide of the rows.
struct Row {
  MenuKit& kit;
  std::uint32_t text;
  int counter;
  int selected;
  int previous;
  int last;
  int textX;
  int slide;
  int rowY;
  bool above;
  bool below;

  void fadeSave(Site save, Site gaugeSite, Site fadeSite, int steps, int max, bool inverse) const {
    kit.colourSave(save, 0, 0xFB);
    const float g = kit.gauge(gaugeSite, counter, steps, max);
    kit.colourFade(fadeSite, 0xFB, static_cast<int>(inverse ? 127.0f - g : g));
  }
  // A bar of `w` extra width at `y` with the colours fetched at the two sites and the sprites' ids.
  void barAt(Site widthSite, Site colourA, Site colourB, Site spriteA, int id, int x, int y, int w, int endId, int endX) const {
    std::uint32_t colour = kit.colour(colourA, 0xFB);
    kit.spriteWidth(widthSite, id, x, y, w, colour);
    colour = kit.colour(colourB, 0xFB);
    kit.sprite(spriteA, endId, endX, y, 0xFFFFFF, 1, colour);
  }
  int faded(Site gaugeSite, int c, int steps, int max) const { return static_cast<int>(kit.gauge(gaugeSite, c, steps, max)); }
};

Row makeRow(MenuKit& kit, int index, std::uint32_t text, int count) {
  const int counter = asInt(kit.word(word::kCounter));
  const int selected = asInt(kit.word(word::kSelV));
  const int previous = asInt(kit.word(word::kSelVPrev));
  const int last = count - 1;
  const int width = kit.textWidth(kRow[0], 6, text);
  const int textX = 0x70 - width / 2;
  const bool above = selected - 1 == previous || selected + last == previous;   // the previous selection is the row above (with the wrap)
  const bool below = selected + 1 == previous || selected - last == previous;
  int slide;
  if (above) slide = 0x1C - static_cast<int>(kit.gauge(kRow[1], counter, kFadeSteps, 0x1C));
  else slide = static_cast<int>(kit.gauge(kRow[2], counter, kFadeSteps, 0x1C)) - 0x1C;
  const int rowY = (index - 1) * 0x1C;
  return Row{kit, text, counter, selected, previous, last, textX, slide, rowY, above, below};
}

// The row's text as it rests, with no fade (shared by several rows of the window).
void drawPlainRow(const Row& r) {
  const std::uint32_t colour = r.kit.colour(kRow[79], 0xFB);
  r.kit.text(kRow[80], 6, r.textX, r.rowY + r.slide + 0x94, r.text, colour);
}

// The window's row 0.
void drawWindowRow0(const Row& r) {
  MenuKit& kit = r.kit;
  if (r.above) {
    r.fadeSave(kRow[3], kRow[4], kRow[5], 6, 0x7F, true);
    const int w = kit.textWidth(kRow[6], 6, r.text);
    const int grow = w / 2 - r.faded(kRow[7], r.counter - 6, 0xC, w / 2);
    r.barAt(kRow[9], kRow[8], kRow[10], kRow[11], 0x53, kBarLeft - grow, r.slide + 0x74, grow * 2 + 0xC, 0x57, grow + 0x70);
    kit.colourRestore(kRow[12], 0, 0xFB);
    kit.textFaded(kRow[14], 6, r.textX, r.slide + 0x78, r.text, 0xFB, r.faded(kRow[13], r.counter - 6, 1, 0x7F));
    r.fadeSave(kRow[15], kRow[16], kRow[17], kFadeSteps, 0x7F, false);
    r.barAt(kRow[19], kRow[18], kRow[20], kRow[21], 0x53, kBarLeft, r.slide + 0x58, 0xC, 0x57, kBarEnd);
  } else {
    r.fadeSave(kRow[22], kRow[23], kRow[24], kFadeSteps, 0x7F, true);
    r.barAt(kRow[26], kRow[25], kRow[27], kRow[28], 0x53, kBarLeft, r.slide + 0x74, 0xC, 0x57, kBarEnd);
  }
  kit.colourRestore(kRow[78], 0, 0xFB);   // the tail the branches above share (the first walk of Free Run: the oracle's is 0x2773E4)
}

// The window's row 1.
void drawWindowRow1(const Row& r) {
  MenuKit& kit = r.kit;
  if (r.below) {   // the block at 0x276E6C
    kit.colourSave(kRow[29], 0, 0xFB);
    kit.colourFade(kRow[31], 0xFB, r.faded(kRow[30], r.counter - 6, 0xC, 0x7F));
    const int w = kit.textWidth(kRow[32], 6, r.text);
    const int grow = r.faded(kRow[33], r.counter, 6, w / 2);
    const int y = r.rowY + r.slide + 0x90;
    r.barAt(kRow[35], kRow[34], kRow[36], kRow[37], 0x53, kBarLeft - grow, y, grow * 2 + 0xC, 0x57, grow + 0x70);
    kit.colourRestore(kRow[38], 0, 0xFB);
    kit.textFaded(kRow[92], 6, r.textX, r.rowY + r.slide + 0x94, r.text, 0xFB, static_cast<int>(127.0f - kit.gauge(kRow[39], r.counter - 6, 0xC, 0x7F)));
  } else {
    drawPlainRow(r);
  }
}

// The window's row 2 (the selected one).
void drawWindowRow2(const Row& r) {
  MenuKit& kit = r.kit;
  kit.colourSave(kRow[40], 0, 0xFB);
  kit.colourFade(kRow[42], 0xFB, static_cast<int>(127.0f - kit.gauge(kRow[41], r.counter, kFadeSteps, 0x7F)));
  int w = kit.textWidth(kRow[43], 6, r.text);
  int grow = r.faded(kRow[44], r.counter, kFadeSteps, w / 2);
  r.barAt(kRow[46], kRow[45], kRow[47], kRow[48], 0x52, kBarLeft - grow, r.slide + 0xAC, grow * 2 + 0xC, 0x56, grow + 0x70);
  kit.colourRestore(kRow[49], 0, 0xFB);
  kit.colourSave(kRow[50], 0, 0xFB);
  kit.colourFade(kRow[52], 0xFB, r.faded(kRow[51], r.counter, kFadeSteps, 0x7F));
  w = kit.textWidth(kRow[53], 6, r.text);
  grow = w / 2 - r.faded(kRow[54], r.counter, kFadeSteps, w / 2);
  const int y = (r.below) ? 200 : 0x90;
  r.barAt(kRow[56], kRow[55], kRow[57], kRow[58], 0x52, kBarLeft - grow, y + r.slide, grow * 2 + 0xC, 0x56, grow + 0x70);
  kit.colourRestore(kRow[59], 0, 0xFB);
  std::uint32_t colour = kit.colour(kRow[60], 0xF8);
  kit.text(kRow[61], 6, r.textX, r.slide + 0xB0, r.text, colour);
}

// The window's row 4.
void drawWindowRow4(const Row& r) {
  MenuKit& kit = r.kit;
  if (!r.above && r.selected + r.last != r.previous) {
    drawPlainRow(r);
  } else {
    kit.colourSave(kRow[63], 0, 0xFB);
    kit.colourFade(kRow[65], 0xFB, r.faded(kRow[64], r.counter - 6, 0xC, 0x7F));
    const int w = kit.textWidth(kRow[66], 6, r.text);
    const int grow = r.faded(kRow[67], r.counter, 6, w / 2);
    const int y = r.rowY + r.slide + 0x90;
    r.barAt(kRow[69], kRow[68], kRow[70], kRow[71], 0x53, kBarLeft - grow, y, grow * 2 + 0xC, 0x57, grow + 0x70);
    kit.colourRestore(kRow[72], 0, 0xFB);
    kit.colourSave(kRow[73], 0, 0xFB);
    kit.colourFade(kRow[75], 0xFB, static_cast<int>(127.0f - kit.gauge(kRow[74], r.counter - 6, 0xC, 0x7F)));
    const std::uint32_t colour = kit.colour(kRow[76], 0xFB);
    kit.text(kRow[77], 6, r.textX, r.rowY + r.slide + 0x94, r.text, colour);
    kit.colourRestore(kRow[78], 0, 0xFB);
  }
}

// The window's row 5.
void drawWindowRow5(const Row& r) {
  MenuKit& kit = r.kit;
  if (r.below) {   // the block at 0x277460
    kit.colourSave(kRow[81], 0, 0xFB);
    kit.colourFade(kRow[83], 0xFB, static_cast<int>(127.0f - kit.gauge(kRow[82], r.counter, 0xC, 0x7F)));
    const int w = kit.textWidth(kRow[84], 6, r.text);
    const int grow = w / 2 - r.faded(kRow[85], r.counter - 0xC, 6, w / 2);
    r.barAt(kRow[87], kRow[86], kRow[88], kRow[89], 0x53, kBarLeft - grow, r.slide + 0x100, grow * 2 + 0xC, 0x57, grow + 0x70);
    kit.colourRestore(kRow[90], 0, 0xFB);
    kit.textFaded(kRow[92], 6, r.textX, r.slide + 0x104, r.text, 0xFB, r.faded(kRow[91], r.counter - 6, 1, 0x7F));
  } else {
    r.barAt(kRow[94], kRow[93], kRow[95], kRow[96], 0x53, kBarLeft, r.slide + 0x100, 0xC, 0x57, kBarEnd);
  }
}

// The window's row 6.
void drawWindowRow6(const Row& r) {
  MenuKit& kit = r.kit;
  kit.colourSave(kRow[97], 0, 0xFB);
  if (r.above) {
    kit.colourFade(kRow[99], 0xFB, static_cast<int>(127.0f - kit.gauge(kRow[98], r.counter, kFadeSteps, 0x7F)));
    r.barAt(kRow[101], kRow[100], kRow[102], kRow[103], 0x53, kBarLeft, r.slide + 0x120, 0xC, 0x57, kBarEnd);
  } else {
    r.barAt(kRow[105], kRow[104], kRow[106], kRow[107], 0x53, kBarLeft, r.slide + 0x120, 0xC, 0x57, kBarEnd);
    kit.colourFade(kRow[109], 0xFB, r.faded(kRow[108], r.counter, kFadeSteps, 0x7F));
    r.barAt(kRow[111], kRow[110], kRow[112], kRow[113], 0x53, kBarLeft, r.slide + 0x13C, 0xC, 0x57, kBarEnd);
  }
  kit.colourRestore(kRow[114], 0, 0xFB);
}

void drawRow(MenuKit& kit, int index, std::uint32_t text, int count) {
  const Row row = makeRow(kit, index, text, count);
  switch (index) {
    case 0: drawWindowRow0(row); break;
    case 1: drawWindowRow1(row); break;
    case 2: drawWindowRow2(row); break;
    case 3: drawPlainRow(row); break;
    case 4: drawWindowRow4(row); break;
    case 5: drawWindowRow5(row); break;
    case 6: drawWindowRow6(row); break;
    default: break;
  }
}

}  // namespace

// ---- 0x277D60 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void courseListDraw(MenuKit& kit) {
  const std::array<int, 16> list = unlocked(kit);
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  ++kit.word(word::kTimer20);
  const int step = asInt(counter);
  const std::uint32_t selection = kit.word(word::kSelV) < 16 ? kit.word(word::kSelV) : 0;
  const std::uint32_t previous = kit.word(word::kSelVPrev) < 16 ? kit.word(word::kSelVPrev) : 0;
  const int courseA = list[selection];
  const int courseB = list[previous];
  std::uint32_t a = kit.colour(kBandColourA, 0xF3);
  std::uint32_t b = kit.colour(kBandColourB, 0xF3);
  gradientLine(kit, kBandTop, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  a = kit.colour(kBandColourC, 0xF3);
  b = kit.colour(kBandColourD, 0xF3);
  gradientLine(kit, kBandBottom, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);
  int alpha = static_cast<int>(127.0f - kit.gauge(kPicGaugeA, step, kFadeSteps, 0x7F));
  runner::spriteFaded(kit, kPicHelperA, 0x2F, 0xD0, 0x6B, 0xFFFFFF, 1, 0xFB, alpha);
  race::send(kit, kPicSendA, kCourseSlots + static_cast<std::uint32_t>(courseA % 7) * 4u);
  alpha = static_cast<int>(kit.gauge(kPicGaugeB, step, kFadeSteps, 0x7F));
  runner::spriteFaded(kit, kPicHelperB, 0x2F, 0xD0, 0x6B, 0xFFFFFF, 1, 0xFB, alpha);
  race::send(kit, kPicSendB, kCourseSlots + static_cast<std::uint32_t>(courseB % 7) * 4u);
  if (courseA > 6) {
    kit.colourSave(kMarkSaveA, 0, 0xFA);
    kit.colourFade(kMarkFadeA, 0xFA, static_cast<int>(127.0f - kit.gauge(kMarkGaugeA, step, kFadeSteps, 0x7F)));
    const std::uint32_t colour = kit.colour(kMarkColourA, 0xFA);
    kit.sprite(kMarkSpriteA, 0x5E, 500, 0x8B, 0xFFFFFF, 1, colour);
    kit.colourRestore(kMarkRestoreA, 0, 0xFA);
  }
  if (courseB > 6) {
    kit.colourSave(kMarkSaveB, 0, 0xFA);
    kit.colourFade(kMarkFadeB, 0xFA, static_cast<int>(kit.gauge(kMarkGaugeB, step, kFadeSteps, 0x7F)));
    const std::uint32_t colour = kit.colour(kMarkColourB, 0xFA);
    kit.sprite(kMarkSpriteB, 0x5E, 500, 0x8B, 0xFFFFFF, 1, colour);
    kit.colourRestore(kMarkRestoreB, 0, 0xFA);
  }
  const std::uint32_t titleColour = kit.colour(kListTitleColour, 0xFB);
  kit.text(kListTitleText, 0, 10, 0x46, exeText(kListTitle), titleColour);
  race::helper(kit, kClipHelper, kClipPacket, {});
  const int count = static_cast<int>(runner::slotByte(kit, kCourseCount));
  for (int i = 0; i < 7 && count > 0; ++i) {
    const int place = ((i + static_cast<int>(selection) + (count - 2)) % count + count) % count;
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kNameFormat, {u1b::FormatArg::text(exeText(kCourseNames + static_cast<std::uint32_t>(list[static_cast<std::size_t>(place < 16 ? place : 0)] % 7) * kCourseStride))});
    drawRow(kit, i, text, count);
  }
  coursePictures(kit, courseA, courseB, courseA, courseB, 0);
}

// ---- 0x279FA0 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void timeOfDayControl(MenuKit& kit, std::uint32_t mode, CourseWords& words) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& counter = kit.word(word::kCounter);
  if (mode == 2) kit.word(word::kTextId) = 0x16;
  else if (mode == 3) kit.word(word::kTextId) = 0x1A;
  hintSet(kit, kTimeHint, 1);
  if (subMode == kSubFadeIn && kit.fadeInStep(kTimeFadeIn) == 1) subMode = kSubChoose;
  if (subMode == kSubChoose && asInt(counter) > 0x13 && kit.listNav(kTimeNav, static_cast<int>(courseByte(kit, words.course, 0)), 1, 0, 0)) counter = 0;
  if (subMode == kSubConfirm || (asInt(counter) > 0x13 && subMode == kSubChoose && kit.listConfirm(kTimeConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kTimeFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      words.timeOfDay = asWord(static_cast<std::int8_t>(courseByte(kit, words.course, 1 + kit.word(word::kSelH))));
      resetSelections(kit);
      subMode = kSubFadeIn;
      ++kit.word(word::kState);
      kit.word(word::kFlag) = 0;
    }
  }
  if (subMode == kSubCancel || (asInt(counter) > 0x13 && subMode == kSubChoose && kit.listCancel(kTimeCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kTimeFadeOutCancel)) {
      subMode = kSubCancel;
    } else {
      subMode = kSubFadeIn;
      --kit.word(word::kState);
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
    }
  }
}

// ---- 0x2797B0 ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
namespace {

constexpr Site kTimeTitleColour = 0x27985C, kTimeTitleText = 0x27987C;
constexpr Site kGlyphSave = 0x279950, kGlyphGaugeSel = 0x279998, kGlyphFadeSel = 0x2799B8, kGlyphGaugeSelB = 0x2799C8;
constexpr Site kGlyphGaugePrev = 0x2799FC, kGlyphFadePrev = 0x279A14, kGlyphGaugePrevB = 0x279A24, kGlyphFadeIdle = 0x279A4C;
constexpr Site kGlyphA = 0x279AA4, kGlyphFadeMid = 0x279AB0, kGlyphB = 0x279AE0, kGlyphC = 0x279B10, kGlyphRestore = 0x279B1C, kGlyphSprite = 0x279B40;
constexpr Site kWashColourA = 0x279B60, kWashColourB = 0x279B6C, kWashLine = 0x279B90, kWashGauge = 0x279BC0, kWashSpriteA = 0x279BF8, kWashSendA = 0x279C48, kWashGaugeB = 0x279C60, kWashSpriteB = 0x279C94, kWashSendB = 0x279CCC;
constexpr std::uint32_t kSlideX[5] = {0, 0x56, 0xD4, 0x152, 0x1A8};

// One of the five time-of-day glyphs (`id` at `slot`): the chosen one fades in, the one left fades out, the others rest; the glyph's 3D mesh, then its sprite.
void timeGlyph(MenuKit& kit, int step, std::int64_t id, std::uint32_t slot, int selectedId, int previousId) {
  kit.colourSave(kGlyphSave, 0, 0xF3);
  std::uint32_t tint;
  if (id == selectedId) {
    kit.colourFade(kGlyphFadeSel, 0xF3, static_cast<int>(96.0f - kit.gauge(kGlyphGaugeSel, step, 0x14, 0x60)));
    tint = (static_cast<std::uint32_t>(static_cast<int>(kit.gauge(kGlyphGaugeSelB, step, 0x14, 0x60))) << 24) + 0x20808080u;
  } else if (id == previousId) {
    kit.colourFade(kGlyphFadePrev, 0xF3, static_cast<int>(kit.gauge(kGlyphGaugePrev, step, 0x14, 0x60)));
    tint = (static_cast<std::uint32_t>(static_cast<int>(kit.gauge(kGlyphGaugePrevB, step, 0x14, -0x60))) << 24) + 0x80808080u;
  } else {
    kit.colourFade(kGlyphFadeIdle, 0xF3, 0x60);
    tint = 0x20808080u;
  }
  const float x = static_cast<float>(kSlideX[slot < 5 ? slot : 0]) + 107.0f;
  const std::uint32_t paint = kit.state().kit.colours[0xF3];
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::ClassMesh), kGlyphA, {3, 0xB300, bitsOf(x), bitsOf(204.0f), bitsOf(1.0f), paint});
  kit.colourFade(kGlyphFadeMid, 0xF3, 0x1A);
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::ClassMesh), kGlyphB, {3, 0xB300, bitsOf(x), bitsOf(204.0f), kit.exeWord(0x33373C), kit.state().kit.colours[0xF3]});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::ClassMesh), kGlyphC, {3, 0xB300, bitsOf(x), bitsOf(204.0f), kit.exeWord(0x333740), kit.state().kit.colours[0xF3]});
  kit.colourRestore(kGlyphRestore, 0, 0xF3);
  kit.sprite(kGlyphSprite, static_cast<int>(id) + 0x2C, static_cast<int>(kSlideX[slot < 5 ? slot : 0]) + 0x1C, 0xBF, 0xFFFFFF, 1, tint);
}

// The wash over the page (a gradient of lines) and the two course pictures fading in and out.
void timeWash(MenuKit& kit, int step, int selectedId, int previousId) {
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(kWashColourA, 0x80);
    const std::uint32_t b = kit.colour(kWashColourB, 0x80);
    gradientLine(kit, kWashLine, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  int alpha = static_cast<int>(kit.gauge(kWashGauge, step, 0x14, 0x50));
  kit.sprite(kWashSpriteA, 0x2B, 0, 0, 0xFFFFFF, 1, (static_cast<std::uint32_t>(alpha) << 24) | 0x808080u);
  race::send(kit, kWashSendA, kCourseSlots + static_cast<std::uint32_t>(selectedId + 0x15) * 4u);
  alpha = static_cast<int>(80.0f - kit.gauge(kWashGaugeB, step, 0x14, 0x50));
  kit.sprite(kWashSpriteB, 0x2B, 0, 0, 0xFFFFFF, 1, (static_cast<std::uint32_t>(alpha) << 24) | 0x808080u);
  race::send(kit, kWashSendB, kCourseSlots + static_cast<std::uint32_t>(previousId + 0x15) * 4u);
}

}  // namespace

void timeOfDayDraw(MenuKit& kit, const CourseWords& words) {
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  const int step = asInt(counter);
  const std::uint32_t course = words.course;
  std::uint32_t colour = kit.colour(kTimeTitleColour, 0xFB);
  kit.text(kTimeTitleText, 1, 0xAE, 0x56, exeText(kTimeTitle), colour);
  const int selectedId = static_cast<std::int8_t>(courseByte(kit, course, 1 + kit.word(word::kSelH)));
  const int previousId = static_cast<std::int8_t>(courseByte(kit, course, 1 + kit.word(word::kSelHPrev)));
  std::int64_t id = 0;
  std::uint32_t slot = 0;
  int u = 0;
  while (true) {
    const std::uint32_t kind = courseByte(kit, course, 0);
    bool draw = false;
    bool skipIncrement = false;
    if (kind == 2) {
      if (u == 1 || u == 3) {
        id = static_cast<std::int8_t>(courseByte(kit, course, u == 1 ? 1u : 2u));
        slot = u == 1 ? 1u : 3u;
        draw = true;
      }
    } else if (kind < 3) {
      if (kind == 1) {
        if (u != 2) {
          ++u;
          skipIncrement = true;
        } else {
          id = static_cast<std::int8_t>(courseByte(kit, course, 1));
          slot = 2;
          draw = true;
        }
      } else {
        draw = true;
      }
    } else if (kind != 3) {
      draw = true;
    } else if (u == 1) {
      u = 2;
      skipIncrement = true;
    } else if (u != 3) {
      id = u / 2;
      slot = static_cast<std::uint32_t>(u);
      draw = true;
    }
    if (draw) {
      timeGlyph(kit, step, id, slot, selectedId, previousId);
      ++u;
    } else if (!skipIncrement) {
      ++u;
    }
    if (u > 4) break;
  }
  timeWash(kit, step, selectedId, previousId);
}

}  // namespace kamata::ui::menu::kit::ext::course_list
