#include "ui/menu/screens/select_class_round/select_class_round.h"

#include <cstring>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the trace's `ra`; a site marked "(disassembly)" is not reached by W1 and is the `jal` address plus 8) ------------------------------------------------------------------------------------------
// 0x265850.
constexpr Site kFadeIn = 0x2658CC, kFadeOut = 0x265914;
// 0x262558, the class list (case 0 and 1).
constexpr Site kHintClassList = 0x262678;   // (disassembly)
// 0x262558, the round list (case 2 and 3).
constexpr Site kHintStandard = 0x263144, kHintExtra = 0x263160, kHintMaximum = 0x2631A0;   // (EXTRA: W34; MAXIMUM: W36)
constexpr Site kCancelB = 0x263300, kLayoutB = 0x263328, kEnterModeList = 0x263338;   // the last two: (disassembly)
constexpr Site kSave1 = 0x26336C, kCueRoundIn = 0x26338C, kLetterGauge = 0x2633AC, kLetterEase = 0x2633D4, kLetterFade = 0x2633F4, kLetterDepth = 0x263428, kRestore1 = 0x26345C;
constexpr Site kSave2 = 0x263468, kDarkenGaugeA = 0x2634A0, kDarkenGaugeB = 0x2634B8, kDarken = 0x2634D4, kRestore2 = 0x263518;
constexpr Site kSave3 = 0x26356C, kBoxGaugeA = 0x263580, kBoxGaugeB = 0x263598, kBoxFade = 0x2635B0, kRestore3 = 0x263600;
constexpr Site kLineColour = 0x263620, kLineEase = 0x263640, kLine = 0x26367C, kSlide = 0x263690;
constexpr Site kTitleWidth = 0x2641B4, kTitleGauge = 0x2641E4, kTitleLeft = 0x264208, kTitleEase = 0x26423C, kTitleRight = 0x264260;
constexpr Site kNoteWidth = 0x26427C, kNoteEaseA = 0x2642B0, kNoteA = 0x2642D4, kNoteEaseB = 0x2642F0, kNoteB = 0x264314;
constexpr Site kBoxSaveA = 0x264320, kBoxSaveB = 0x26432C, kBoxEaseA = 0x264348, kBoxFadeA = 0x264360, kBoxEaseB = 0x26437C, kBoxFadeB = 0x264394, kBoxRestoreA = 0x2643A8, kBoxRestoreB = 0x2643B4;
constexpr Site kRuleColour = 0x2643C8, kRuleEase = 0x2643FC;
constexpr Site kRuleGauge[4] = {0x264430, 0x264470, 0x2644B0, 0x2644F0};
constexpr Site kRuleLine[4] = {0x26445C, 0x26449C, 0x2644DC, 0x26451C};
constexpr Site kBarSave = 0x264548, kBarEase = 0x26456C, kBarFade = 0x264584, kBarColour = 0x264590, kBarFill = 0x2645A8, kBarRestore = 0x2645B8;
constexpr Site kHeadGaugeA = 0x2645DC, kHeadA = 0x264600, kHeadGaugeB = 0x264614, kHeadB = 0x264638, kHeadWidth = 0x264654, kHeadGaugeC = 0x264678, kHeadC = 0x2646A0, kHeadGaugeD = 0x2646B4, kHeadD = 0x2646D8;
constexpr Site kPlateSaveA = 0x2646E4, kPlateSaveB = 0x2646F0, kPlateGaugeA = 0x264704, kPlateFadeA = 0x26471C, kPlateGaugeB = 0x264730, kPlateFadeB = 0x264748, kPlateColourA = 0x264750, kPlateColourB = 0x264778;
constexpr Site kPlateRestoreA = 0x2647A4, kPlateRestoreB = 0x2647B0;
constexpr Site kLineWidth[3] = {0x2647CC, 0x26487C, 0x26492C};
constexpr Site kLineEaseA[3] = {0x2647F8, 0x2648A8, 0x264958};
constexpr Site kLineTextA[3] = {0x264820, 0x2648D0, 0x264980};
constexpr Site kLineEaseB[3] = {0x26483C, 0x2648EC, 0x26499C};
constexpr Site kLineTextB[3] = {0x264860, 0x264910, 0x2649C0};
// 0x262558, the wait and the loading list (case 4 and 5).
constexpr Site kHintWait = 0x264A08, kHintWaitFourth = 0x2649F8, kCueWait = 0x264A48, kCancelC = 0x264A80, kWaitGauge = 0x264ACC, kWaitWidth = 0x264B74, kWaitEase = 0x264B88, kWaitText = 0x264BB8;
constexpr Site kWaitFadeGauge = 0x264BCC, kWaitFadePacket = 0x264BE0;
constexpr Site kSlotSave = 0x264C1C, kSlotGaugeA = 0x264C40, kSlotFadeA = 0x264C58, kSlotGaugeB = 0x264C80, kCueSlot = 0x264CAC, kSlotRestoreA = 0x264D14, kSlotSaveB = 0x264D20;
constexpr Site kSlotGaugeC = 0x264DA4, kSlotFadeC = 0x264DBC, kSlotFadeFull = 0x264DD0, kSlotGaugeD = 0x264E08, kSlotFadeD = 0x264E20, kSlotGaugeE = 0x264E4C, kSlotFadeE = 0x264E64;
constexpr Site kDigitColour = 0x264EB4, kDigit = 0x264ED4, kLastDigitColour = 0x264F28, kLastDigit = 0x264F48, kSlotRestoreB = 0x264F78;
constexpr Site kNameGauge = 0x265288, kNameSave = 0x2652A0, kNameFade = 0x2652C4, kNameEase = 0x2652EC, kNameColour = 0x265300, kNameRestore = 0x26532C, kNamePacket = 0x265320;
constexpr Site kInfoText[3] = {0x2653A0, 0x2653E0, 0x265424};
constexpr Site kCuePick = 0x265218;
constexpr Site kClassGauge[3] = {0x26507C, 0x2650DC, 0x265124};
constexpr Site kClassText[3] = {0x2650A0, 0x265100, 0x265148};
constexpr Site kRunGaugeA = 0x265528, kRunGaugeB = 0x265548, kRunGaugeC = 0x265568, kRunLine = 0x26559C, kRunPacket = 0x2655B0, kScanColourA = 0x2655B8, kScanColourB = 0x2655C4, kScanLine = 0x2655E8;
constexpr Site kPicGauge = 0x2656E0, kPicSprite = 0x265738, kPicSprite2 = 0x265784, kPicSend = 0x26575C, kPicSend2 = 0x2657A8;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCourseByRound = 0x305368, kTimeByRound = 0x3053D8, kCaptionBasis = 0x3055B8, kCaptionNormal = 0x3055A0;
constexpr std::uint32_t kLapsByClass = 0x305518, kLengthTable = 0x30527E, kVariantsByClass = 0x3054B8;
constexpr std::uint32_t kFmtPlain = 0x333EC0, kFmtWord = 0x333EC8, kFmtHeader = 0x32C1C0, kFmtTitle = 0x333EB8, kFmtNote = 0x32C268, kFmtLineA = 0x32C278, kFmtLineB = 0x32C2B0, kFmtLineC = 0x32C2E0;
constexpr std::uint32_t kFmtLength = 0x32C388, kFmtLaps = 0x32C3A8, kFmtVariant = 0x32C3B8;
constexpr std::uint32_t kFmtClassName = 0x32C350, kFmtClassLevel = 0x32C360, kFmtClassLine = 0x32C370;
constexpr std::uint32_t kClassFunction = 0x262558;
constexpr std::uint32_t kRect = 0x1D6AC40;
constexpr std::uint32_t kClassPlateSprite = 0x20, kCoursePlateSprite = 0x1F;   // the sheets of the class and course name plates (`0x24C208`'s sprites)
constexpr std::uint32_t kPacketFill = 0x259D98, kPacketGlow = 0x25A110;
constexpr std::uint16_t kSceneLetters = view::kindOf(view::MenuSceneKind::ClassLetters), kSceneMesh = view::kindOf(view::MenuSceneKind::ClassMesh);
constexpr std::uint32_t kClassAddress = 0x1E2D14A, kClassSideAddress = 0x1E2D14C, kRoundAddress = 0x1E2D14E;
constexpr std::uint32_t kStageWidth[5] = {0x16, 0x15, 0x13, 0x13, 0x22};

// The screen's pool: the two game globals the round list keeps (`0x333EB0`, `0x333EB4`) and what it hands to the runner. Padding free.
struct ClassRound {
  std::uint32_t cursorBack = 0;      // 0x333EB0
  std::uint32_t pending = 0;         // 0x333EB4
  std::uint32_t finished = 0;
  std::uint32_t course = 0;
  std::uint32_t timeOfDay = 0;
  std::uint32_t reverse = 0;
};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int toInt(float v) { return static_cast<int>(v); }
std::uint32_t bitsOf(float v) {
  std::uint32_t bits;
  std::memcpy(&bits, &v, sizeof bits);
  return bits;
}

using Arg = u1b::FormatArg;

// A text the game formats with "%s" from a pointer of a table: the pointer's string, in the pool as a format record.
std::uint32_t pointedText(MenuKit& kit, std::uint32_t format, std::uint32_t tableAddress) {
  return u1b::bufferText(kit.context().frame, format, {Arg::text(exeText(runner::tableWord(kit, tableAddress)))});
}

int recordClass(MenuKit& kit) { return static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress)); }

// The 3D letters the game draws through `0x258CD8` are scene requests: their cursor (x, y, z) says where.
void letters(MenuKit& kit, Site site, std::uint32_t which, float x, float y, float z) {
  runner::sceneWords(kit, kSceneLetters, site, {which, bitsOf(x), bitsOf(y), bitsOf(z)});
  // The flat model's own request (K8 R4, docs/formats/MENU_MODELS.md 3 and 4): the mesh index and mode of the game's call `0x24C0D0(table, index, mode)` for each of the five sites, and the colour word the kit's table holds now.
  static const std::uint32_t meshOf[5] = {3, 3, 0, 3, 0}, modeOf[5] = {0xB300, 0xB310, 0xB300, 0xB310, 0xB300};
  runner::sceneWords(kit, kSceneMesh, site, {meshOf[which], modeOf[which], bitsOf(x), bitsOf(y), bitsOf(z), kit.state().kit.colours[0xF3]});
}

// The class's name plate, `0x24C208(0x20, x, y, 0, selection, 0x40, colour)`: sprite 0x20's cell moved down its sheet by the class's row, at full height, in the colour the call before fetched (an inline packet: the
// builder draws it, the walks compare the colour fetch).
void classPlate(MenuKit& kit, Site colourSite, int colourId, int x, int y, std::uint32_t row) {
  namespace cell = view::sprite_cell_packet;
  const std::uint32_t colour = kit.colour(colourSite, colourId);
  kit.directPacket(colourSite, cell::kKind, {kClassPlateSprite, cell::place(x, y), cell::cell(0, row, 0x40), colour});
}

// The fade of an entry that the case 2 and 3 text lines use: `127 - ease`.
int easeAlpha(MenuKit& kit, Site site, int counter) { return toInt(127.0f - kit.gaugeEased(site, counter - 0xA0, 0x3C, 0x8C, 200, 0x7F)); }

// `0x265A20`: the random course order of a class of four rounds and each course's variant. The generator is seeded from the hardware counter the game reads at `0x211A68` (an input of the menus: outside[2]).
// The order and the variants are written into the game's tables (the sixth rows `0x3053C8` and `0x305438`): the kit's outside words, which `runner::tableWord` answers those addresses from.
void shuffleCourses(MenuKit& kit) {
  auto& outside = kit.state().outside;
  outside[runner::kGameRngWord] = outside[runner::kGameRngSeedWord] & 0xFFFF;
  int pool[6] = {0, 1, 2, 3, 4, 5};
  for (std::size_t i = 0; i < 4; ++i) {
    const int left = 6 - static_cast<int>(i);
    const int pick = static_cast<int>(runner::gameRandom(kit, 0x265AA0) % static_cast<std::uint32_t>(left));
    outside[outside_word::kGpOrder + i] = asWord(pool[pick]);
    for (int j = pick; j < left - 1; ++j) pool[j] = pool[j + 1];
  }
  for (std::size_t i = 0; i < 4; ++i) {
    const std::uint32_t r = runner::gameRandom(kit, 0x265B10);
    const std::uint32_t course = outside[outside_word::kGpOrder + i];
    const std::uint32_t count = runner::tableWord(kit, 0x30527A + course * 0x24) & 0xFF;   // a signed byte in the game; the course's number of variants
    const std::uint32_t pick = (course != 5 && count != 0) ? r % count : 0;
    outside[outside_word::kGpVariant + i] = runner::tableWord(kit, 0x30527B + pick + course * 0x24) & 0xFF;
  }
  outside[outside_word::kGpShuffled] = 1;
}

// ---- 0x262558, cases 2 and 3: the round list -------------------------------------------------------------------------------------------------------------------------------------------------------------------
// ---- 0x262558, cases 0 and 1: the class list -------------------------------------------------------------------------------------------------------------------------------------------------------------------
// A career that has beaten a class (`gp_milestones` of 1 or more) is asked which class to race: STANDARD, then EXTRA once a class is beaten, MAXIMUM after two. The list fades in (counter 0 to 0x50, the title lines
// from counter 100), a decision on a row takes the screen on (flag 1, counter 100: the title fades out) to the round list (flag 2, counter 0xA0), the cancel goes back to the mode list.
// Sites: the `jal` address plus 8 (disassembly of 0x262558; this branch is walked by W33).
constexpr Site kClassCancel = 0x262690, kClassLayout = 0x2626B4, kClassEnterModeList = 0x2626C4, kClassConfirm = 0x26272C;
constexpr Site kClassTitleWidth = 0x2627D0, kClassTitleGauge = 0x2627F8, kClassTitleLeft = 0x26281C, kClassTitleGaugeB = 0x262838, kClassTitleRight = 0x26285C;
constexpr Site kClassSaveA = 0x262868, kClassSaveB = 0x262874, kClassGaugeA = 0x262888, kClassFadeA = 0x2628A0, kClassGaugeB = 0x2628B4, kClassFadeB = 0x2628CC;
constexpr Site kClassPlateColourA = 0x2628D4, kClassPlateColourB = 0x2628FC, kClassRestoreA = 0x262928, kClassRestoreB = 0x262934, kClassNav = 0x262968;
constexpr Site kClassHeadGauge = 0x2629D0, kClassHeadText = 0x262A08;
constexpr Site kClassLineWidth[3] = {0x262A24, 0x262ACC, 0x262B74};
constexpr Site kClassLineEaseA[3] = {0x262A48, 0x262AF0, 0x262B98};
constexpr Site kClassLineTextA[3] = {0x262A74, 0x262B1C, 0x262BC4};
constexpr Site kClassLineEaseB[3] = {0x262A8C, 0x262B34, 0x262BDC};
constexpr Site kClassLineTextB[3] = {0x262AB0, 0x262B58, 0x262C00};
constexpr Site kClassSave2A = 0x262C20, kClassSave2B = 0x262C2C, kClassGauge2A = 0x262C3C, kClassFade2A = 0x262C54, kClassEase2A = 0x262C6C, kClassFade2B = 0x262C84;
constexpr Site kClassGauge2C = 0x262C94, kClassFade2C = 0x262CAC, kClassEase2C = 0x262CC4, kClassFade2D = 0x262CDC, kClassNameWidth = 0x262CF4, kClassCursorGauge = 0x262D0C;
constexpr Site kClassCursorColour[2] = {0x262D48, 0x262D88}, kClassCursorBar[2] = {0x262D64, 0x262DA0}, kClassCursorSideColour[2] = {0x262DBC, 0x262DF8}, kClassCursorSide[2] = {0x262DDC, 0x262E18};
constexpr Site kClassRestore2A = 0x262E24, kClassRestore2B = 0x262E30, kClassSave3A = 0x262E3C, kClassSave3B = 0x262E48, kClassSave3C = 0x262E54;
constexpr Site kClassEase3[3] = {0x262E6C, 0x262E9C, 0x262ECC}, kClassFade3[3] = {0x262E84, 0x262EB4, 0x262EE4};
constexpr Site kClassRowWidthOn = 0x262F1C, kClassRowColourOn = 0x262F34, kClassRowTextOn = 0x262F4C, kClassRowWidthOff = 0x262F5C, kClassRowColourOff = 0x262F74, kClassRowTextOff = 0x262F8C;
constexpr Site kClassRowShadowColour = 0x262F98, kClassRowShadowText = 0x262FB8, kClassRestore3A = 0x262FE0, kClassRestore3B = 0x262FF4, kClassRestore3C = 0x263000;
constexpr Site kClassSave4 = 0x26300C, kClassEase4 = 0x263024, kClassFade4 = 0x263044, kClassRuleGauge = 0x263054, kClassRuleColourA = 0x263070, kClassRuleColourB = 0x263080, kClassRule = 0x2630A4, kClassRestore4 = 0x2630B0;

// The class list's hint, the cancel, and the decision that takes the screen on (the title fading out) to the round list.
void classListInput(MenuKit& kit, ClassRound& s) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const std::uint32_t sub = kit.word(word::kSubMode);
  hintSet(kit, kHintClassList, 2);
  if (sub == 1 && kit.listCancel(kClassCancel, 0) != 0) {
    if (flag != 1) {
      kit.layoutBlock(kClassLayout, kit.state().outside[outside_word::kLayoutPage]);   // the argument is `*0x1E306E8`, the loader's pointer: not in any trace block
      kit.enterScreen(kClassEnterModeList, 0x1A, 4, 1);
    }
    flag = 0;
    counter = 0;
  }
  kit.word(word::kTextId) = 1;
  if (counter > 0x3B) kit.word(word::kTextId) = selV + 2;
  if (flag == 1 || (counter > 0x13 && sub == 1 && kit.listConfirm(kClassConfirm, 0) != 0)) {
    if (flag == 0) {
      flag = 1;
      counter = 100;
    }
    if (counter == 0xA0 || (counter != 100 && sub == 1 && kit.pads().pad[0].decision != 0)) {
      timer24 = 0x12;
      flag = 2;
      counter = 0xA0;
      kit.word(word::kTimer18) = 0;
      s.pending = 0;
    }
    const std::uint32_t titleRef = exeText(kFmtTitle);   // (the game copies the title's format into the shared buffer first: no logged call)
    const int titleWidth = kit.textWidth(kClassTitleWidth, 0, titleRef);
    runner::textFaded(kit, kClassTitleLeft, 0, 0x140 - titleWidth / 2, 0x6A, 0xFB, toInt(127.0f - kit.gauge(kClassTitleGauge, asInt(counter) - 100, 0x3C, 0x7F)), titleRef);
    runner::textFaded(kit, kClassTitleRight, 0, 0x142 - titleWidth / 2, 0x6C, 0xF6, toInt(127.0f - kit.gauge(kClassTitleGaugeB, asInt(counter) - 100, 0x3C, 0x7F)), titleRef);
    kit.colourSave(kClassSaveA, 0, 0xFB);
    kit.colourSave(kClassSaveB, 1, 0xF6);
    kit.colourFade(kClassFadeA, 0xFB, toInt(127.0f - kit.gauge(kClassGaugeA, asInt(counter) - 100, 0x3C, 0x7F)));
    kit.colourFade(kClassFadeB, 0xF6, toInt(127.0f - kit.gauge(kClassGaugeB, asInt(counter) - 100, 0x3C, 0x7F)));
    classPlate(kit, kClassPlateColourA, 0xFB, 0x7A, 0x91, selV);
    classPlate(kit, kClassPlateColourB, 0xF6, 0x7C, 0x93, selV);
    kit.colourRestore(kClassRestoreA, 0, 0xFB);
    kit.colourRestore(kClassRestoreB, 1, 0xF6);
  }
}

MenuResult classList(MenuKit& kit, ClassRound& s) {
  classListInput(kit, s);
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const int rows = record.gp_milestones + 1;
  if (flag == 0 && kit.listNav(kClassNav, rows, 0, 0, 0)) timer24 = 0;
  ++timer24;
  if (counter != 0x50) ++counter;
  const int c = asInt(counter);
  runner::textFaded(kit, kClassHeadText, 0, 0x10, 0x43, 0xFB, toInt(127.0f - kit.gauge(kClassHeadGauge, c, 0x3C, 0x7F)), exeText(kFmtHeader));
  const std::uint32_t lineRefs[3] = {exeText(0x32C1D0), exeText(0x32C1E0), exeText(0x32C220)};
  const int lineFont[3] = {0, 5, 5};
  const int lineY[3] = {0x62, 0x7A, 0x84};
  for (int i = 0; i < 3; ++i) {
    const int width = kit.textWidth(kClassLineWidth[i], lineFont[i], lineRefs[i]);
    runner::textFaded(kit, kClassLineTextA[i], lineFont[i], 0x140 - width / 2, lineY[i], 0xFB, toInt(127.0f - kit.gaugeEased(kClassLineEaseA[i], c, 0x3C, 100, 0xA0, 0x7F)), lineRefs[i]);
    runner::textFaded(kit, kClassLineTextB[i], lineFont[i], 0x142 - width / 2, lineY[i] + 2, 0xF6, toInt(127.0f - kit.gaugeEased(kClassLineEaseB[i], c, 0x3C, 100, 0xA0, 0x7F)), lineRefs[i]);
  }
  const int top = record.gp_milestones == 1 ? 0x10 : 0;
  kit.colourSave(kClassSave2A, 0, 0xFB);
  kit.colourSave(kClassSave2B, 1, 0xF6);
  kit.colourFade(kClassFade2A, 0xFB, toInt(127.0f - kit.gauge(kClassGauge2A, asInt(timer24), 0x12, 0x7F)));
  kit.colourFade(kClassFade2B, 0xFB, toInt(127.0f - kit.gaugeEased(kClassEase2A, c, 0x3C, 100, 0xA0, 0x7F)));
  kit.colourFade(kClassFade2C, 0xF6, toInt(127.0f - kit.gauge(kClassGauge2C, asInt(timer24), 0x12, 0x7F)));
  kit.colourFade(kClassFade2D, 0xF6, toInt(127.0f - kit.gaugeEased(kClassEase2C, c, 0x3C, 100, 0xA0, 0x7F)));
  const std::uint32_t nameRef = inlineLabel(kClassFunction, selV + 1);
  const int nameWidth = kit.textWidth(kClassNameWidth, 0, nameRef);
  const int half = toInt(kit.gauge(kClassCursorGauge, asInt(timer24), 0x12, nameWidth / 2));
  const int cursorWidth = half * 2 + 0xE;
  const int cursorY = top + asInt(selV) * 0x20 + 0x9C;
  kit.spriteWidth(kClassCursorBar[0], 0x54, 0x134 - half, cursorY, cursorWidth, kit.colour(kClassCursorColour[0], 0xFB));
  kit.spriteWidth(kClassCursorBar[1], 0x54, 0x136 - half, cursorY + 2, cursorWidth, kit.colour(kClassCursorColour[1], 0xF6));
  kit.sprite(kClassCursorSide[0], 0x58, half + 0x142, cursorY, 0xFFFFFF, 1, kit.colour(kClassCursorSideColour[0], 0xFB));
  kit.sprite(kClassCursorSide[1], 0x58, half + 0x144, cursorY + 2, 0xFFFFFF, 1, kit.colour(kClassCursorSideColour[1], 0xF6));
  kit.colourRestore(kClassRestore2A, 0, 0xFB);
  kit.colourRestore(kClassRestore2B, 1, 0xF6);
  kit.colourSave(kClassSave3A, 0, 0xFB);
  kit.colourSave(kClassSave3B, 1, 0xF8);
  kit.colourSave(kClassSave3C, 2, 0xF6);
  const int ids[3] = {0xFB, 0xF8, 0xF6};
  for (int i = 0; i < 3; ++i) kit.colourFade(kClassFade3[i], ids[i], toInt(127.0f - kit.gaugeEased(kClassEase3[i], c, 0x3C, 100, 0xA0, 0x7F)));
  int y = top + 0xA0;
  for (int i = 0; i < rows; ++i) {
    // The three names the function builds on its stack, nine bytes apart; a row past them (a card with more milestones than the list has names) reads the zeroed stack: the empty text.
    const std::uint32_t label = i < 3 ? inlineLabel(kClassFunction, asWord(i) + 1) : stackSlotText(kExeTextEmpty, asWord(i) * 9);
    const bool chosen = asInt(selV) == i;
    const int width = kit.textWidth(chosen ? kClassRowWidthOn : kClassRowWidthOff, 0, label);
    const int x = 0x140 - width / 2;
    kit.text(chosen ? kClassRowTextOn : kClassRowTextOff, 0, x, y, label, kit.colour(chosen ? kClassRowColourOn : kClassRowColourOff, chosen ? 0xF8 : 0xFB));
    kit.text(kClassRowShadowText, 0, x + 2, y + 2, label, kit.colour(kClassRowShadowColour, 0xF6));
    y += 0x20;
  }
  kit.colourRestore(kClassRestore3A, 0, 0xFB);
  kit.colourRestore(kClassRestore3B, 1, 0xF8);
  kit.colourRestore(kClassRestore3C, 2, 0xF6);
  kit.colourSave(kClassSave4, 0, 0xF3);
  kit.colourFade(kClassFade4, 0xF3, toInt(127.0f - kit.gaugeEased(kClassEase4, c, 0x3C, 100, 0xA0, 0x7F)));
  const int rule = toInt(kit.gauge(kClassRuleGauge, c, 0x1E, 0x82));
  const std::uint32_t ruleA = kit.colour(kClassRuleColourA, 0xF3);
  const std::uint32_t ruleB = kit.colour(kClassRuleColourB, 0xF3);
  gradientLine(kit, kClassRule, 0x140 - rule, 0x72, rule + 0x140, 0x72, ruleA, ruleB, 0xFFFFFF);
  kit.colourRestore(kClassRestore4, 0, 0xF3);
  runner::classBackdrop(kit, 0, 0);
  return MenuResult{};
}

// ---- 0x262558, cases 2 and 3 for EXTRA: the four rounds that scroll ------------------------------------------------------------------------------------------------------------------------------------------------
// The EXTRA row shows the name of the chosen round (the table of the class names by difficulty, five a difficulty: the row's round is the entry after the class's own) with an arrow each side, and the two rounds
// either side of it above and below; Down and Up (the repeat word) move the round, the lines slide by `cursorBack` and `timer24`. A round past the progress shows a lock and a notice instead of the arrows.
constexpr Site kExtraCueDown = 0x263710, kExtraCueUp = 0x263750, kCueExtraRefused = 0x263220;
constexpr Site kExtraWidth = 0x2637B4;
constexpr Site kExtraLockSave = 0x2637E8, kExtraLockGauge = 0x263800, kExtraLockFade = 0x263818, kExtraLockColour = 0x263828, kExtraLockSprite = 0x263848, kExtraLockRestore = 0x263854;
constexpr Site kExtraNoticeGauge = 0x263874, kExtraNoticeText = 0x263898, kExtraNameGaugeA = 0x2638F0, kExtraNameTextA = 0x263914;
constexpr Site kExtraOpenSave = 0x26393C, kExtraOpenGauge = 0x263954, kExtraOpenFade = 0x26396C, kExtraOpenColour = 0x26397C, kExtraOpenSprite = 0x26399C, kExtraOpenRestore = 0x2639A8;
constexpr Site kExtraNameGaugeB = 0x2639D0, kExtraNameTextB = 0x2639F4, kExtraArrowGauge = 0x263A18, kExtraArrowText = 0x263A3C;
constexpr Site kExtraEaseSave = 0x263A50, kExtraEaseGauge = 0x263A74, kExtraEaseFade = 0x263A8C, kExtraEaseColour = 0x263A9C, kExtraEaseSprite = 0x263ABC, kExtraEaseRestore = 0x263AC8;
constexpr Site kExtraEaseNameGauge = 0x263AF4, kExtraEaseNameText = 0x263B18, kExtraEaseArrowGauge = 0x263B44, kExtraEaseArrowText = 0x263B68;
constexpr Site kExtraRowGauge = 0x263BB0, kExtraRowWidth = 0x263C3C;
constexpr Site kExtraRowGaugeA[4] = {0x263CBC, 0x263D10, 0x263D58, 0x263D8C}, kExtraRowTextA[4] = {0x263CE0, 0x263D34, 0x263D7C, 0x263DB0};
constexpr Site kExtraRowEase[4] = {0x263E04, 0x263E64, 0x263EB8, 0x263EF8}, kExtraRowTextB[4] = {0x263E28, 0x263E88, 0x263EDC, 0x263F1C};
constexpr Site kExtraEndWidth = 0x263FCC, kExtraEndGauge[4] = {0x26401C, 0x264070, 0x2640B4, 0x2640E8}, kExtraEndText[4] = {0x264040, 0x264094, 0x2640D8, 0x26410C};

// The name of the round `index` of the difficulty's row of names (the four rounds of EXTRA follow the class's own name).
std::uint32_t extraName(MenuKit& kit, int index) { return pointedText(kit, kFmtPlain, kCaptionBasis + asWord(kit.record().difficulty * 5 + index) * 4); }

void extraRows(MenuKit& kit, ClassRound& s, int c, int slide) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const std::uint32_t arrowRef = exeText(kFmtWord);
  if (flag == 2 && c > 0xDB) {
    if ((kit.pads().pad[0].repeat & kPadDown) != 0) {
      s.cursorBack = 1;
      timer24 = 0;
      timer18 = timer18 == 3 ? 0 : timer18 + 1;
      s.pending = 0;
      kit.sound(kExtraCueDown, SoundFn::Cue, {0, 0xFFFF, 3});
    }
    if ((kit.pads().pad[0].repeat & kPadUp) != 0) {
      timer24 = 0;
      timer18 = timer18 == 0 ? 3 : timer18 - 1;
      s.cursorBack = asWord(-1);
      s.pending = 0;
      kit.sound(kExtraCueUp, SoundFn::Cue, {0, 0xFFFF, 3});
    }
  }
  const std::uint32_t nameRef = extraName(kit, asInt(timer18) + 1);
  const int nameWidth = kit.textWidth(kExtraWidth, 2, nameRef);
  const bool window = static_cast<std::uint32_t>(c - 0xDC) < 0x50u;
  if (window) {
    if (record.gp_progress < asInt(timer18) + 1) {   // a round not open yet: the lock, the notice and the round's name fade in over the notice's clock
      kit.colourSave(kExtraLockSave, 3, 0xFB);
      kit.colourFade(kExtraLockFade, 0xFB, toInt(127.0f - kit.gauge(kExtraLockGauge, asInt(timer24), 0x12, 0x20)));
      kit.sprite(kExtraLockSprite, asInt(timer18) + 0xDB, 0xB4, 0xB7, 0xFFFFFF, 1, kit.colour(kExtraLockColour, 0xFB));
      kit.colourRestore(kExtraLockRestore, 3, 0xFB);
      runner::textFaded(kit, kExtraNoticeText, 6, 0x11C, 0xBB, 0xFC, toInt(127.0f - kit.gauge(kExtraNoticeGauge, asInt(timer24), 0x12, 0x7F)), exeText(0x32C258));
      runner::textFaded(kit, kExtraNameTextA, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraNameGaugeA, asInt(timer24), 0x12, 0xC)), nameRef);
      runner::textFaded(kit, kExtraArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraArrowGauge, asInt(timer24), 0x12, 0xC)), arrowRef);
    } else {
      kit.colourSave(kExtraOpenSave, 3, 0xFB);
      kit.colourFade(kExtraOpenFade, 0xFB, toInt(127.0f - kit.gauge(kExtraOpenGauge, asInt(timer24), 0x12, 0x7F)));
      kit.sprite(kExtraOpenSprite, asInt(timer18) + 0xDB, 0xB4, 0xB7, 0xFFFFFF, 1, kit.colour(kExtraOpenColour, 0xFB));
      kit.colourRestore(kExtraOpenRestore, 3, 0xFB);
      runner::textFaded(kit, kExtraNameTextB, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraNameGaugeB, asInt(timer24), 0x12, 0x7F)), nameRef);
      runner::textFaded(kit, kExtraArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraArrowGauge, asInt(timer24), 0x12, 0x7F)), arrowRef);
    }
  } else {
    kit.colourSave(kExtraEaseSave, 3, 0xFB);
    kit.colourFade(kExtraEaseFade, 0xFB, toInt(127.0f - kit.gaugeEased(kExtraEaseGauge, c - 0xA0, 0x3C, 0x8C, 200, 0x7F)));
    kit.sprite(kExtraEaseSprite, asInt(timer18) + 0xDB, 0xB4, 0xB7, 0xFFFFFF, 1, kit.colour(kExtraEaseColour, 0xFB));
    kit.colourRestore(kExtraEaseRestore, 3, 0xFB);
    runner::textFaded(kit, kExtraEaseNameText, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraEaseNameGauge, c - 0xA0, 0x3C, 0x7F)), nameRef);
    runner::textFaded(kit, kExtraEaseArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gaugeEased(kExtraEaseArrowGauge, c - 0xA0, 0x3C, 0x8C, 200, 0x7F)), arrowRef);
  }
  // The three rows below the chosen one (the names of the next rounds, with the arrows' text beside them), then, in the window, the row that scrolls in or out. `cursorBack` is the last move's direction.
  float shift = 0.0f;
  int rowY = 0xDE;
  for (int row = 1; row < 4; ++row) {
    const int move = asInt(s.cursorBack) * -0x14;
    shift = static_cast<float>(toInt(kit.gauge(kExtraRowGauge, asInt(timer24), 0x12, move))) - static_cast<float>(move);
    const std::uint32_t rowRef = extraName(kit, (row + asInt(timer18)) % 4 + 1);
    const int half = kit.textWidth(kExtraRowWidth, 2, rowRef) / 2;
    const int y1 = toInt(static_cast<float>(rowY) + shift), y2 = toInt(static_cast<float>(rowY + 2) + shift);
    const bool slidIn = window && ((row == 1 && asInt(s.cursorBack) == -1) || (row == 3 && asInt(s.cursorBack) == 1));
    const auto fade = [&](int k) {   // the alpha of the k-th text: the notice's clock while the row slides in, else the page's ease
      return slidIn ? toInt(127.0f - kit.gauge(kExtraRowGaugeA[k], asInt(timer24), 0x12, 0x7F)) : toInt(127.0f - kit.gaugeEased(kExtraRowEase[k], c - 0xA0, 0x3C, 0x8C, 200, 0x7F));
    };
    const auto at = [&](int k) { return slidIn ? kExtraRowTextA[k] : kExtraRowTextB[k]; };
    runner::textFaded(kit, at(0), 2, 300 - half, y1, 0xFB, fade(0), rowRef);
    runner::textFaded(kit, at(1), 2, 0x12E - half, y2, 0xF6, fade(1), rowRef);
    runner::textFaded(kit, at(2), 2, half + 300, y1, 0xFB, fade(2), arrowRef);
    runner::textFaded(kit, at(3), 2, half + 0x12E, y2, 0xF6, fade(3), arrowRef);
    rowY += 0x14;
  }
  if (window) {
    const int edge = asInt(s.cursorBack) != -1 ? 0 : 4;
    const std::uint32_t endRef = extraName(kit, (edge + asInt(timer18)) % 4 + 1);
    const int half = kit.textWidth(kExtraEndWidth, 2, endRef) / 2;
    const int base = (edge - 1) * 0x14;
    const int y1 = toInt(static_cast<float>(base + 0xDE) + shift), y2 = toInt(static_cast<float>(base + 0xE0) + shift);
    runner::textFaded(kit, kExtraEndText[0], 2, 300 - half, y1, 0xFB, toInt(kit.gauge(kExtraEndGauge[0], asInt(timer24), 0x12, 0x7F)), endRef);
    runner::textFaded(kit, kExtraEndText[1], 2, 0x12E - half, y2, 0xF6, toInt(kit.gauge(kExtraEndGauge[1], asInt(timer24), 0x12, 0x7F)), endRef);
    runner::textFaded(kit, kExtraEndText[2], 2, half + 300, y1, 0xFB, toInt(kit.gauge(kExtraEndGauge[2], asInt(timer24), 0x12, 0x7F)), arrowRef);
    runner::textFaded(kit, kExtraEndText[3], 2, half + 0x12E, y2, 0xF6, toInt(kit.gauge(kExtraEndGauge[3], asInt(timer24), 0x12, 0x7F)), arrowRef);
  }
}

// The title of the chosen class (the row of the list's names), its two arrows and the note below (STANDARD and MAXIMUM: the EXTRA row draws its rounds instead).
void classTitle(MenuKit& kit, int c, int slide, std::uint32_t selV, int difficulty) {
  const std::uint32_t titleRef = pointedText(kit, kFmtPlain, kCaptionBasis + asWord(difficulty * 5 + (selV == 2 ? 5 : 0)) * 4);
  const int titleWidth = kit.textWidth(kTitleWidth, 2, titleRef);
  runner::textFaded(kit, kTitleLeft, 2, slide - (titleWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kTitleGauge, c - 0xA0, 0x3C, 0x7F)), titleRef);
  const std::uint32_t wordRef = exeText(kFmtWord);
  runner::textFaded(kit, kTitleRight, 2, slide + titleWidth / 2 + 300, 0xB8, 0xFB, easeAlpha(kit, kTitleEase, c), wordRef);
  const std::uint32_t noteRef = exeText(kFmtNote);
  const int noteWidth = kit.textWidth(kNoteWidth, 5, noteRef);
  runner::textFaded(kit, kNoteA, 5, -(noteWidth / 2) + 0x140, 0xD7, 0xF3, easeAlpha(kit, kNoteEaseA, c), noteRef);
  runner::textFaded(kit, kNoteB, 5, -(noteWidth / 2) + 0x142, 0xD9, 0xF6, easeAlpha(kit, kNoteEaseB, c), noteRef);
  kit.colourSave(kBoxSaveA, 0, 0xF3);
  kit.colourSave(kBoxSaveB, 1, 0xF6);
  kit.colourFade(kBoxFadeA, 0xF3, easeAlpha(kit, kBoxEaseA, c));
  kit.colourFade(kBoxFadeB, 0xF6, easeAlpha(kit, kBoxEaseB, c));
  runner::arrowBoxes(kit);
  kit.colourRestore(kBoxRestoreA, 0, 0xF3);
  kit.colourRestore(kBoxRestoreB, 1, 0xF6);
}

// ---- 0x262558, cases 2 and 3: the round list -------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The round list's hint and text id, the decision (the refusal of a round past the progress, the shuffle of the courses), the cancel, and the clocks.
void roundListInput(MenuKit& kit, ClassRound& s) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const int difficulty = record.difficulty;
  if (selV == 1) {   // EXTRA: the four rounds, a set of one text id per round the first tick after each move
    hintSet(kit, kHintExtra, 2);
    if (s.pending++ == 0) kit.word(word::kTextId) = asWord(difficulty + asInt(timer18) * 0xB + 0xD);
  } else if (selV == 0) {
    hintSet(kit, kHintStandard, 0xC);
    kit.word(word::kTextId) = asWord(difficulty + 6);
  } else if (selV == 2) {
    hintSet(kit, kHintMaximum, 0xC);
    kit.word(word::kTextId) = 0x32;
  }
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  const bool decided = kit.pads().pad[0].decision != 0;
  if (flag == 3 || (asInt(counter) > 0xB4 && decided)) {
    if (selV == 1 && record.gp_progress < asInt(timer18) + 1) {   // a round past the progress: the refusal cue, its text, the notice's own clock
      kit.sound(kCueExtraRefused, SoundFn::Cue, {0x235, 0xFFFF, 3});
      kit.word(word::kTextId) = 5;
      s.pending = asWord(-0x78);
    } else {
      if (flag == 2) {
        counter = 300;
        runner::setPrefixHalf(kit, kClassAddress, selV == 0 ? 0u : (selV == 2 ? 5u : timer18 + 1));
        flag = 3;
        runner::setPrefixHalf(kit, kClassSideAddress, selV != 0 ? 1u : 0u);
      }
      if (counter == 400 || (decided && asInt(counter) > 0x140)) {
        shuffleCourses(kit);
        counter = 400;
        flag = 4;
      }
    }
  }
  if (kit.word(word::kSubMode) == 1 && kit.listCancel(kCancelB, 0) != 0) {
    counter = 0;
    flag = 0;
    if (record.gp_milestones == 0) {
      kit.layoutBlock(kLayoutB, kit.state().outside[outside_word::kLayoutPage]);   // the argument is `*0x1E306E8`, the loader's pointer: not in any trace block
      kit.enterScreen(kEnterModeList, 0x1A, 4, 1);
    }
  }
  ++timer24;
  if (counter != 299) ++counter;
}

// The big letters of the round list: the class's letters sliding in over the dark box, and the four boxes.
void roundListLetters(MenuKit& kit, int c) {
  kit.colourSave(kSave1, 0, 0xF3);
  if (c == 0x12D) kit.sound(kCueRoundIn, SoundFn::Cue, {8, 0xFFFF, 3});
  float depth = 0.0f;
  if (c > 299) {
    const float slideX = kit.gauge(kLetterGauge, c - 300, 100, 0x168);
    const float ease = kit.gaugeEased(kLetterEase, c - 300, 0x10, 0x14, 100, 0x2F);
    kit.colourFade(kLetterFade, 0xF3, toInt(127.0f - ease));
    const float rise = kit.gauge(kLetterDepth, c - 300, 0x50, 2);
    depth = 2.5f - rise;
    letters(kit, kLetterDepth, 0, (slideX - 100.0f) + 80.0f, 192.0f, depth);
  }
  kit.colourRestore(kRestore1, 0, 0xF3);
  kit.colourSave(kSave2, 0, 0xF3);
  const float depthLimit = runner::tableReal(kit, 0x3334D8);
  if (c > 299 && depth <= depthLimit) {
    const float slideB = kit.gauge(kDarkenGaugeA, c - 300, 100, -0xB4);
    const float dim = kit.gauge(kDarkenGaugeB, c - 300, 100, 0x7F);
    runner::colourDarken(kit, 0x60, toInt(127.0f - dim));
    letters(kit, kDarken, 1, slideB + 300.0f, 192.0f, depthLimit);
  }
  kit.colourRestore(kRestore2, 0, 0xF3);
  for (int i = 0; i < 4; ++i) {
    if (runner::prefixHalf(kit, kClassAddress) != 4 || i < 1) {
      kit.colourSave(kSave3, 0, 0xF3);
      const float slide = kit.gauge(kBoxGaugeA, c - 0x154, 0x3C, 0xB4);
      const float fade = kit.gauge(kBoxGaugeB, c - 0x154, 0x3C, 0x7F);
      kit.colourFade(kBoxFade, 0xF3, toInt(127.0f - fade));
      letters(kit, kSave3, 2, slide + 50.0f, static_cast<float>(i) * 52.0f + 110.0f, runner::tableReal(kit, 0x3334DC));
      kit.colourRestore(kRestore3, 0, 0xF3);
    }
  }
}

// The line across the list, and the title of the chosen class or the EXTRA rows.
void roundListTitle(MenuKit& kit, ClassRound& s, int c, std::uint32_t selV, int difficulty) {
  std::uint32_t line = kit.colour(kLineColour, 0xF3);
  line = line + asWord(toInt(kit.gaugeEased(kLineEase, c - 0xA0, 0x3C, 0x8C, 200, 0x7F))) * 0x1000000u - 0x80000000u;
  gradientLine(kit, kLine, 0x60, 0x122, 0x220, 0x122, line, line, 0xFFFFFF);
  const int slide = toInt(kit.gauge(kSlide, c - 300, 100, -0xB4));
  if (selV == 1) extraRows(kit, s, c, slide);
  else classTitle(kit, c, slide, selV, difficulty);
}

// The bars across the screen.
void roundListBars(MenuKit& kit, int c, std::uint32_t selV) {
  const std::uint32_t barColour = kit.colour(kRuleColour, 0xF3);
  const std::uint32_t rule = barColour + asWord(toInt(kit.gaugeEased(kRuleEase, c - 0xA0, 0x3C, 0x8C, 200, 0x7F))) * 0x1000000u - 0x80000000u;
  const int g0 = toInt(kit.gauge(kRuleGauge[0], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[0], 0, 0xB0, g0, 0xB0, rule, rule, 0xFFFFFF);
  const int g1 = toInt(kit.gauge(kRuleGauge[1], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[1], 0, 0xB2, g1, 0xB2, rule, rule, 0xFFFFFF);
  const int g2 = toInt(kit.gauge(kRuleGauge[2], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[2], 0x280, 0xCE, 0x280 - g2, 0xCE, rule, rule, 0xFFFFFF);
  const int g3 = toInt(kit.gauge(kRuleGauge[3], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[3], 0x280, 0xD0, 0x280 - g3, 0xD0, rule, rule, 0xFFFFFF);
  const int tint = asInt(selV) + 0x71;
  kit.colourSave(kBarSave, 0, tint);
  kit.colourFade(kBarFade, tint, toInt(127.0f - kit.gaugeEased(kBarEase, c - 0xA0, 0x3C, 0x8C, 200, 0x68)));
  const std::uint32_t tintColour = kit.colour(kBarColour, tint);
  kit.fill(kBarFill, kRect, 0, 0xB3, 0x280, 0x1C, tintColour, 0xFFFFFF, 1);
  kit.colourRestore(kBarRestore, 0, tint);
}

// The heading and the three lines at the foot.
void roundListFoot(MenuKit& kit, int c, std::uint32_t selV) {
  const std::uint32_t headerRef = exeText(kFmtHeader);
  runner::textFaded(kit, kHeadA, 0, 0x10, 0x43, 0xFB, toInt(kit.gauge(kHeadGaugeA, c - 300, 0x3C, 0x7F)), headerRef);
  runner::textFaded(kit, kHeadB, 0, 0x12, 0x45, 0xF6, toInt(kit.gauge(kHeadGaugeB, c - 300, 0x3C, 0x7F)), headerRef);
  const std::uint32_t titleTwo = exeText(kFmtTitle);
  const int widthTwo = kit.textWidth(kHeadWidth, 0, titleTwo);
  runner::textFaded(kit, kHeadC, 0, -(widthTwo / 2) + 0x140, 0x6A, 0xFB, toInt(kit.gauge(kHeadGaugeC, c - 300, 0x3C, 0x7F)), titleTwo);
  runner::textFaded(kit, kHeadD, 0, -(widthTwo / 2) + 0x142, 0x6C, 0xF6, toInt(kit.gauge(kHeadGaugeD, c - 300, 0x3C, 0x7F)), titleTwo);
  kit.colourSave(kPlateSaveA, 0, 0xFB);
  kit.colourSave(kPlateSaveB, 1, 0xF6);
  kit.colourFade(kPlateFadeA, 0xFB, toInt(kit.gauge(kPlateGaugeA, c - 300, 0x3C, 0x7F)));
  kit.colourFade(kPlateFadeB, 0xF6, toInt(kit.gauge(kPlateGaugeB, c - 300, 0x3C, 0x7F)));
  classPlate(kit, kPlateColourA, 0xFB, 0x7A, 0x91, selV);
  classPlate(kit, kPlateColourB, 0xF6, 0x7C, 0x93, selV);
  kit.colourRestore(kPlateRestoreA, 0, 0xFB);
  kit.colourRestore(kPlateRestoreB, 1, 0xF6);
  const std::uint32_t lineRefs[3] = {exeText(kFmtLineA), exeText(kFmtLineB), exeText(kFmtLineC)};
  const int lineY[3] = {0x128, 0x136, 0x144};
  for (int i = 0; i < 3; ++i) {
    const int width = kit.textWidth(kLineWidth[i], 5, lineRefs[i]);
    runner::textFaded(kit, kLineTextA[i], 5, -(width / 2) + 0x140, lineY[i], 0xFB, easeAlpha(kit, kLineEaseA[i], c), lineRefs[i]);
    runner::textFaded(kit, kLineTextB[i], 5, -(width / 2) + 0x142, lineY[i] + 2, 0xF6, easeAlpha(kit, kLineEaseB[i], c), lineRefs[i]);
  }
}

MenuResult roundList(MenuKit& kit, ClassRound& s, int classRow) {
  (void)classRow;
  roundListInput(kit, s);
  const int c = asInt(kit.word(word::kCounter));
  roundListLetters(kit, c);
  const std::uint32_t selV = kit.word(word::kSelV);
  roundListTitle(kit, s, c, selV, kit.record().difficulty);
  roundListBars(kit, c, selV);
  roundListFoot(kit, c, selV);
  runner::classBackdrop(kit, 0, c - 300);
  return MenuResult{};
}

// ---- 0x262558, cases 4 and 5: the course list that rolls past and the pick ---------------------------------------------------------------------------------------------------------------------------------
// The wait's hint, the decision that starts the roll (the cue, flag 5), the cancel back to the round list, and the counter.
void courseRollInput(MenuKit& kit, ClassRound& s, int classId) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  const bool decided = kit.pads().pad[0].decision != 0;
  hintSet(kit, classId == 4 ? kHintWaitFourth : kHintWait, classId == 4 ? 0xC : 0x12);
  if (asInt(timer20) < 1) {
    if (decided) {
      if (timer20 == 0) kit.sound(kCueWait, SoundFn::Cue, {0xB, 0xFFFF, 3});
      flag = 5;
      ++timer20;
    }
  } else {
    flag = 5;
    ++timer20;
  }
  if (timer20 == 0 && kit.listCancel(kCancelC, 0) != 0) {
    counter = 0xA0;
    flag = 2;
    s.pending = 0xFFFFFFFFu;
  }
  ++counter;
}

// The class's name rolling in over the letters, and the fade that follows the decision.
void courseRollIntro(MenuKit& kit, int classId) {
  const int difficulty = kit.record().difficulty;
  const int t20 = asInt(kit.word(word::kTimer20));
  const float rollX = kit.gauge(kWaitGauge, t20, 0x3C, 200);
  letters(kit, kWaitGauge, 3, rollX + 120.0f, 192.0f, runner::tableReal(kit, 0x3334E0));
  const std::uint32_t nameRef = pointedText(kit, kFmtPlain, kCaptionBasis + asWord(difficulty * 5 + classId) * 4);
  const int nameWidth = kit.textWidth(kWaitWidth, 2, nameRef);
  const int shift = toInt(kit.gauge(kWaitEase, t20, 0x3C, 200));
  runner::textFaded(kit, kWaitText, 2, (shift + 0x78) - nameWidth / 2, 0xB8, 0xFB, 0, nameRef);
  if (t20 > 0) {
    const int fade = toInt(kit.gauge(kWaitFadeGauge, t20, 0x3C, 0x7F));
    kit::ext::race::helper(kit, kWaitFadePacket, kPacketFill, {asWord(fade) << 24, 1});
  }
}

// The four slots of the list of courses, each with its fade and its digits, rolling past until counter 500.
void courseSlots(MenuKit& kit, int c, int classId) {
  int stageShift = 0;
  for (int i = 0; i < 4; ++i, stageShift += 0x18) {
    if (classId == 4 && i >= 1) continue;
    kit.colourSave(kSlotSave, 0, 0xF3);
    float lift = 0.0f;
    if (i < 1) {
      if (c == 0x208) kit.sound(kCueSlot, SoundFn::Cue, {9, 0xFFFF, 3});
    } else {
      kit.colourFade(kSlotFadeA, 0xF3, toInt(kit.gauge(kSlotGaugeA, c - 0x1E0, 0x28, 0x7F)));
      lift = kit.gauge(kSlotGaugeB, c - 0x1E0, 0x28, i * -0x28);
    }
    letters(kit, kSlotSave, 4, 230.0f, static_cast<float>(i) * 52.0f + 110.0f + lift, runner::tableReal(kit, 0x3334E4));
    kit.colourRestore(kSlotRestoreA, 0, 0xF3);
    kit.colourSave(kSlotSaveB, 0, 0xFB);
    int y = 0;
    if (classId == 4 || c < 500) {
      if (c < 0x1CC || i == 0) {
        const float f = kit.gauge(kSlotGaugeD, c - 400, 0x1E, 0x7F);
        kit.colourFade(kSlotFadeD, 0xFB, toInt(127.0f - f));
      } else {
        const float f = kit.gauge(kSlotGaugeE, c - ((3 - i) * 5 + 0x1CC), 0x1E, 0x7F);
        kit.colourFade(kSlotFadeE, 0xFB, toInt(f));
      }
      y = i * 0x34;
    } else {
      int phase = ((4 - i) * 500 + c + 0x460) % 2000;
      bool drawn = true;
      if (phase < 0x605) {
        if (phase > 0x4F) {
          kit.colourFade(kSlotFadeFull, 0xFB, 0x7F);
          drawn = false;
        } else {
          phase = 0x50 - phase;
        }
      } else {
        phase -= 0x604;
      }
      if (drawn) {
        const float f = kit.gauge(kSlotGaugeC, phase, 0x50, 0x7F);
        kit.colourFade(kSlotFadeC, 0xFB, toInt(127.0f - f));
      }
    }
    // The five digits of the slot and the last, each a sprite of the game's table whose frame the game shifts in place.
    std::uint32_t x = 0;
    for (int k = 0; k < 5; ++k) {
      const std::uint32_t colour = kit.colour(kDigitColour, 0xFB);
      kit.sprite(kDigit, 0x1E, asInt(x + 0xFA), y + 0x60, 0xFFFFFF, 1, colour);
      kit.context().frame.calls.back().extra[0] = asWord(0x18 * k);
      x += kStageWidth[k];
    }
    const std::uint32_t colour = kit.colour(kLastDigitColour, 0xFB);
    kit.sprite(kLastDigit, 0x1E, asInt(x + 0xFA), y + 0x60, 0xFFFFFF, 1, colour);
    kit.context().frame.calls.back().extra[0] = asWord(0x18 * 5 + stageShift);
    kit.colourRestore(kSlotRestoreB, 0, 0xFB);
  }
}

// The class's name, its level and a line, once the list has stopped (counter 0x208 on).
void courseClassText(MenuKit& kit, int c, int classId) {
  if (c > 0x207) {
    // The class's name, its level and a line, fading in once the list has stopped. The names are labels the game builds on its stack, nine bytes apart: STANDARD, EXTRA (four times), MAXIMUM.
    // (They are a second table of six on this branch's stack, nine bytes apart, copied from the executable's text at 0x32C318: the inline reader reads the function's first table only.)
    const std::uint32_t label = exeText(0x32C318 + asWord(classId) * 9);
    const std::uint32_t refs[3] = {u1b::bufferText(kit.context().frame, kFmtClassName, {Arg::text(label)}),
                                   pointedText(kit, kFmtClassLevel, kCaptionNormal + asWord(classId) * 4), exeText(kFmtClassLine)};
    const int rows[3] = {0xCA, 0xDE, 0xF2};
    for (int k = 0; k < 3; ++k) {
      const float f = kit.gauge(kClassGauge[k], c - 0x208, 0x50, 0x7F);
      runner::textFaded(kit, kClassText[k], 0xB, 0xFA, rows[k], 0xFB, toInt(127.0f - f), refs[k]);
    }
  }
}

// The pick's information for each slot, once the list has stopped (counter 500 on): the course's picture fades, its length, the laps and the variants.
void coursePicks(MenuKit& kit, int c, int classId, int classRow) {
  const std::uint32_t& flag = kit.word(word::kFlag);
  for (int i = 0; i < 4; ++i) {
    if (c <= 499) continue;
    int phase;
    if (classId == 4) {
      if (i > 0) continue;
      phase = c + 0x460 < 0x6A5 ? 0 : 0x6A4;
    } else {
      phase = ((4 - i) * 500 + c + 0x460) % 2000;
    }
    const std::uint32_t remainder = asWord(phase % 500);
    if (remainder == 0x46 && i == 0 && flag == 4) kit.sound(kCuePick, SoundFn::Cue, {9, 0xFFFF, 3});
    int level = 0;
    bool measured = false;
    int source = 0;
    if (c < 0x244 || classId == 4) {
      if (i == 0) {
        source = phase - 0x604;
        measured = true;
      }
    } else if (phase < 0x605) {
      if (phase <= 0x4F) {
        source = 0x50 - phase;
        measured = true;
      }
    } else {
      source = phase - 0x604;
      measured = true;
    }
    if (measured) level = toInt(kit.gauge(kNameGauge, source, 0x50, 0x7F));
    kit.colourSave(kNameSave, 0, 0x51);
    kit.colourFade(kNameFade, 0x51, (0x7F - level) * 0x1000000 >> 24);
    const std::uint32_t row = asWord(classRow) * 0x10 + asWord(i) * 4;
    const std::uint32_t course = runner::tableWord(kit, kCourseByRound + row);
    const std::uint32_t plateAlpha = asWord(toInt(kit.gauge(kNameEase, level, 0x40, 0x40)));
    const std::uint32_t plateColour = kit.colour(kNameColour, 0x51);
    // `0x24C208(0x1F, 0xFA, 0x88, 0, course, height, colour)`: the course's name plate (sprite 0x1F's cell moved down by the course), opening with the eased height.
    kit.directPacket(kNamePacket, view::sprite_cell_packet::kKind, {kCoursePlateSprite, view::sprite_cell_packet::place(0xFA, 0x88), view::sprite_cell_packet::cell(0, course, plateAlpha), plateColour});
    kit.colourRestore(kNameRestore, 0, 0x51);
    const int length = runner::tableHalf(kit, kLengthTable + course * 0x24);   // (the decompile ORs the draw's phase into the address; the walk's texts show it does not take part)
    const std::uint32_t shade = 0x808080u + (asWord(level) << 24);
    kit.text(kInfoText[0], 6, 0xFA, 0x90, u1b::bufferText(kit.context().frame, kFmtLength, {Arg::number(length / 1000), Arg::number(length % 1000)}), shade);
    kit.text(kInfoText[1], 6, 0xFA, 0xA0, u1b::bufferText(kit.context().frame, kFmtLaps, {Arg::number(asInt(runner::tableWord(kit, kLapsByClass + asWord(classId) * 4)))}), shade);
    kit.text(kInfoText[2], 6, 0xFA, 0xB0, u1b::bufferText(kit.context().frame, kFmtVariant, {Arg::number(asInt(runner::tableWord(kit, kVariantsByClass + asWord(i) * 4 + asWord(classId) * 0x10)))}), shade);
    if (phase > 0x62C) {
      const std::uint32_t selV = kit.word(word::kSelV);
      if (selV == 1) {   // EXTRA: the text of the round's course; on the random rounds also the course and its variant into the first two bytes of the record's event log (`0x1E2F400`, `0x1E2F401`)
        kit.word(word::kTextId) = asWord(asInt(kit.word(word::kTimer18)) * 0xB + i + (classRow == 6 ? 0x14 : 0x10));
        if (classRow == 6) {
          const std::uint32_t course = kit.state().outside[outside_word::kGpOrder + static_cast<std::size_t>(i)];
          career::EventLogEntry& scratch = kit.record().event_log[0];
          scratch.b = static_cast<std::uint8_t>(kit.state().outside[outside_word::kGpVariant + static_cast<std::size_t>(i)]);
          scratch.a = static_cast<std::uint8_t>(classId == 3 ? course + 7 : course);
        }
      } else if (selV == 0) kit.word(word::kTextId) = asWord(i + 9);
      else if (selV == 2) kit.word(word::kTextId) = asWord(i + 0x33);
    }
  }
}

// The oval that opens over 80 ticks from counter 500 and the scan lines.
void courseOval(MenuKit& kit, int c) {
  if (c > 499) {
    const int a = toInt(kit.gauge(kRunGaugeA, c - 500, 0x50, 0xF6));
    const int b = toInt(kit.gauge(kRunGaugeB, c - 500, 0x50, 0xA8));
    const int tintLevel = toInt(kit.gauge(kRunGaugeC, c - 500, 0x50, 0x7F));
    const std::uint32_t rule = asWord(tintLevel) << 24 | 0xB2FFu;
    gradientLine(kit, kRunLine, 0xF0, 0xC2, 0x26C, 0xC2, rule, rule, 0xFFFFFF);
    // `0x25A110(a, b, x, y)`: the black outside an oval of half-axes a and b round (x, y), which opens over 80 ticks: the course roll shows only through it. Recorded as the race helpers record it (its
    // arguments in `ints`), so the builder's oval draws it (it was a bare packet with its arguments in `extra`, which nothing drew: the roll showed at once over the whole screen).
    kit::ext::race::helper(kit, kRunPacket, kPacketGlow, {asWord(a), asWord(b), 0x1A3, 0xCE});
    for (int y = 0; y < 0x1C0; y += 4) {
      const std::uint32_t c0 = kit.colour(kScanColourA, 0x80);
      const std::uint32_t c1 = kit.colour(kScanColourB, 0x80);
      gradientLine(kit, kScanLine, 0, y, 0x280, y, c0, c1, 0xFFFFFF);
    }
  }
}

// The course pictures that show through the oval.
void courseRollPictures(MenuKit& kit, int c, int classId, int classRow) {
  for (int i = 0; i < 4; ++i) {
    if (c <= 499) continue;
    int level;
    if (classId == 4) {
      if (i >= 1) continue;
      int base = 0x6A4;
      if ((4 - i) * 500 + c + 0x460 < 0x6A5) base = 0;
      level = toInt(kit.gauge(kPicGauge, base - 0x604, 0x50, 0x5A));
    } else {
      int phase = ((4 - i) * 500 + c + 0x460) % 2000;
      if (phase < 0x605) {
        if (phase < 0x50) level = toInt(kit.gauge(kPicGauge, 0x50 - phase, 0x50, 0x50));
        else level = 0;
      } else {
        level = toInt(kit.gauge(kPicGauge, phase - 0x604, 0x50, 0x50));
      }
    }
    if (level != 0) {
      const std::uint32_t course = runner::tableWord(kit, kCourseByRound + asWord(i) * 4 + asWord(classRow) * 0x10);
      const std::uint32_t shade = 0x808080u + (asWord(level) << 24);
      // The course's picture and its time of day, each closed by the send of its upload `0x21F980(..., 0x1E30798[n])` (the course file's slots: the course at 7 + n, the time of day at 14 + n), so that
      // each round shows its own course (as `coursePictures` does).
      kit.sprite(kPicSprite, asInt(course + 0x22), 0xE0, 0x46, 0xFFFFFF, 1, shade);
      kit::ext::race::send(kit, kPicSend, kit::ext::race::kSendCourse0 + (course + 7) * 4);
      kit.sprite(kPicSprite2, 0x29, 0, 0, 0xFFFFFF, 1, shade);
      kit::ext::race::send(kit, kPicSend2, kit::ext::race::kSendCourse0 + (course + 14) * 4);
    }
  }
}

MenuResult courseRoll(MenuKit& kit, ClassRound& s, int classRow) {
  const int classId = recordClass(kit);
  courseRollInput(kit, s, classId);
  courseRollIntro(kit, classId);
  std::uint32_t& counter = kit.word(word::kCounter);
  const int c = asInt(counter);
  courseSlots(kit, c, classId);
  courseClassText(kit, c, classId);
  coursePicks(kit, c, classId, classRow);
  courseOval(kit, c);
  courseRollPictures(kit, c, classId, classRow);
  if ((kit.pads().pad[0].pressed & kPadDown) != 0 && c % 500 < 0x1A5) counter = asWord(c - c % 500 + 0x1A4);
  return MenuResult{};
}

}  // namespace

void enterSelectClassRound(MenuKit& kit, std::size_t row) {
  ClassRound s;
  s.cursorBack = kit.exeWord(0x333EB0);   // the two globals keep what the executable's data holds until the round list first writes them (the EXTRA row reads the first before it moves)
  s.pending = kit.exeWord(0x333EB4);
  writePool(kit.state(), row, s);
}

SelectClassRoundResult selectClassRoundResult(const MenuState& state, std::size_t row) {
  const ClassRound s = readPool<ClassRound>(state, row);
  SelectClassRoundResult result;
  result.finished = s.finished != 0;
  result.course = s.course;
  result.timeOfDay = s.timeOfDay;
  result.reverse = s.reverse;
  return result;
}

MenuResult stepSelectClassRound(MenuKit& kit, std::size_t row) {
  ClassRound s = readPool<ClassRound>(kit.state(), row);
  s.finished = 0;
  std::uint32_t& subMode = kit.word(word::kSubMode);
  const career::Record& record = kit.record();
  const int classValue = recordClass(kit);
  const int classRow = (record.gp_progress < 5 || classValue < 1 || classValue > 3) ? classValue : 6;

  // 0x265850: the fade in, and the fade out that ends the screen.
  if (subMode == 0) {
    if (kit.fadeInStep(kFadeIn) == 1) subMode = 1;
    kit.word(word::kTimer20) = 0;
    kit.word(word::kSelV) = 0;
    kit.word(word::kFlag) = 0;
    kit.word(word::kTimer24) = 0;
  }
  if (subMode == 2 || kit.word(word::kTimer20) == 0x3C) {
    if (kit.fadeOutStep(kFadeOut)) {
      s.timeOfDay = runner::tableWord(kit, kTimeByRound + asWord(classRow) * 0x10);
      s.course = runner::tableWord(kit, kCourseByRound + asWord(classRow) * 0x10);
      s.reverse = runner::prefixHalf(kit, kClassAddress) == 3 ? 1u : 0u;
      runner::setPrefixHalf(kit, kRoundAddress, 0);
      if (runner::prefixHalf(kit, kClassAddress) == 4) {
        for (std::size_t k = 0; k < 6; ++k) {
          career::CarState& state = kit.record().car_state[2 + 3 * k];
          if (kit.record().car_state[1 + 3 * k] == career::CarState::Won && state == career::CarState::Locked) state = career::CarState::Available;
        }
      }
      subMode = 0;
      kit.word(word::kCounter) = 0;
      kit.word(word::kTimer20) = 0;
      kit.word(word::kTimer24) = 0;
      kit.word(word::kFlag) = 0;
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      s.finished = 1;
      writePool(kit.state(), row, s);
      return MenuResult{};
    }
    subMode = 2;
  }

  // 0x262558 by the flag word.
  std::uint32_t& flag = kit.word(word::kFlag);
  MenuResult result;
  switch (flag) {
    case 0:
    case 1:
      if (record.gp_milestones < 1) {
        kit.word(word::kTextId) = asWord(record.difficulty + 6);
        kit.word(word::kPrelude) = kPreludeProfile;
        kit.word(word::kTimer24) = 0x12;
        kit.word(word::kCounter) = 0xA0;
        flag = 2;
      } else {
        result = classList(kit, s);
      }
      break;
    case 2:
    case 3:
      result = roundList(kit, s, classRow);
      break;
    case 4:
    case 5:
      result = courseRoll(kit, s, classRow);
      break;
    default:
      break;
  }
  (void)kHintClassList;
  writePool(kit.state(), row, s);
  return result;
}

}  // namespace kamata::ui::menu
