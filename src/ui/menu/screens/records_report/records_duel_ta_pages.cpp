// The pages of screen 18 about the challenges and the Time Attack tables: DUEL (`0x289C40`) and TA:STANDARD, TA:EXTRA, TA:DUEL (`0x28A318`). Sites are the return addresses of the original's calls (jal address plus 8; checked
// against walks W17b and W18).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_page_parts.h"

namespace kamata::ui::menu::records_report {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

// DUEL (`0x289C40`): one of the unlocked challenges, picked by the page (word 0x1E3082C) from the five class bytes at slot 0x58 (those that are 2 or more): its name, the wins (slot 0x36 + id), the two best times (slots
// 0x1F20 and 0x1F1C + 8 * id) and the course's name, then the arrows that show when there is more than one challenge (slot 0x5D), and the course's picture under the scan lines.
constexpr int kDuelColours[3] = {0xFB, 0xF6, 0xF8};   // the colour entries the page saves in slots 2 to 4
constexpr Site kDuelSave[3] = {0x289DE0, 0x289DEC, 0x289DF8}, kDuelGauge[3] = {0x289E08, 0x289E30, 0x289E58}, kDuelFade[3] = {0x289E20, 0x289E48, 0x289E70}, kDuelRestore[3] = {0x28A11C, 0x28A128, 0x28A134};
constexpr ArrowSites kDuelArrows = {{0x28A150, 0x28A164}, {0x28A17C, 0x28A1A8}, {0x28A198, 0x28A1C0}, 0x28A1CC, 0x28A1F4, 0x28A200, 0x28A220, 0x28A228, 0x28A234, 0x28A258, 0x28A270, 0x28A28C, {0x28A298, 0x28A2A4}};

// TA:STANDARD, TA:EXTRA and TA:DUEL (`0x28A318(kind)`, entered by the jumps at 0x28AD70, 0x28AD78 and 0x28AD80): the course the page is on (the 14 flags at slot 0x48 that are set, picked by the page), its name, and the
// five best times with the names of who set them and the average speed, then the arrows, the table's name and the course's picture. Two tables of five rows (16 bytes: the time, then the 12-byte name) per kind and course:
// slot 0x710 + 0x96C * kind + 0x50 * course, or 0x2B0 + ... when the word 0x1E30824 is not 0 (its heading and speed constant differ).
constexpr std::uint32_t kTaTitles = 0x32EB10, kTaHeadingA = 0x32EB30, kTaHeadingB = 0x32EB58, kSpeedFormat = 0x32EB48;
constexpr std::uint32_t kCourseLengths = 0x30527C, kSpeedScaleA = 0x333818, kSpeedScaleB = 0x33381C;   // `lh` at 0x30527E + 0x24 * course (the upper half of the word at 0x30527C); the two floats at gp - 0x6E58 and gp - 0x6E54
constexpr int kTaLayers[5] = {0xF8, 0xFB, 0xF6, 0xFC, 0xFA};
constexpr Site kTaSave[5] = {0x28A484, 0x28A490, 0x28A49C, 0x28A4A8, 0x28A4B4}, kTaGauge[5] = {0x28A4C4, 0x28A4EC, 0x28A514, 0x28A53C, 0x28A564}, kTaFade[5] = {0x28A4DC, 0x28A504, 0x28A52C, 0x28A554, 0x28A57C},
               kTaRestore[5] = {0x28AB10, 0x28AB34, 0x28AB44, 0x28AB58, 0x28AB64};
constexpr bool kTaFadeIsSecond[5] = {false, true, true, false, true};   // which of the two fade values each layer takes
constexpr ArrowSites kTaArrows = {{0x28AB70, 0x28AB7C}, {0x28AB8C, 0x28ABB4}, {0x28ABA4, 0x28ABCC}, 0x28AC4C, 0x28AC74, 0x28AC80, 0x28ACA0, 0x28ACA8, 0x28ACB4, 0x28ACD8, 0x28ACF0, 0x28AD0C, {0x28AD18, 0x28AD24}};

// The sites and positions of one table's columns (the heading and constants differ between the two tables).
struct TaColumns {
  std::uint32_t rankX;
  std::uint32_t timeX, speedX;
  Site rankColours[2], rankText, nameWidth, nameColours[2], nameText, timeColours[2], timeText, speedColours[2], speedText;
  Site timeCall;
};
constexpr TaColumns kTaA = {0xD7, 0x17C, 0x1D9, {0x28A740, 0x28A74C}, 0x28A768, 0x28A788, {0x28A7A4, 0x28A7B0}, 0x28A7CC, {0x28A7F0, 0x28A7FC}, 0x28A818, {0x28A8A0, 0x28A8AC}, 0x28A8C8, 0x28A7E8};
constexpr TaColumns kTaB = {0xE1, 0x186, 0x1DE, {0x28A970, 0x28A97C}, 0x28A998, 0x28A9B8, {0x28A9D4, 0x28A9E0}, 0x28A9FC, {0x28AA20, 0x28AA2C}, 0x28AA48, {0x28AAD0, 0x28AADC}, 0x28AAF8, 0x28AA18};

float floatOf(std::uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof f);
  return f;
}

// One row of a table: the rank, who set the time, the time and the average speed (the course's length times the constant, over the time, over 5280, in the game's single-precision steps, printed as a double).
// A time of 0 gives an infinity, as in the game (not walked: D1932).
void taRow(MenuKit& kit, const SlotBytes& slot, const TaColumns& columns, std::size_t table, std::int32_t row, float lengthTimesScale) {
  auto& frame = kit.context().frame;
  const std::size_t at = table + static_cast<std::size_t>(row) * 16;
  const int y = row * 16 + 0xC9;
  shadowText(kit, kFont, columns.rankColours[0], columns.rankColours[1], columns.rankText, static_cast<int>(columns.rankX), y, u1b::bufferText(frame, kRankFormat, {Arg::number(row + 1)}));
  const std::uint32_t name = runtimeText(frame, slot.text(at + 4, 12));
  const std::int32_t nameWidth = kit.textWidth(columns.nameWidth, kFont, name);
  shadowText(kit, kFont, columns.nameColours[0], columns.nameColours[1], columns.nameText, 0x139 - nameWidth / 2, y, name);
  const std::int32_t time = asInt(slot.u32(at));
  shadowText(kit, kFont, columns.timeColours[0], columns.timeColours[1], columns.timeText, static_cast<int>(columns.timeX), y, timeText(kit, columns.timeCall, time));
  const float speed = lengthTimesScale / static_cast<float>(time) / 5280.0f;
  shadowText(kit, kFont, columns.speedColours[0], columns.speedColours[1], columns.speedText, static_cast<int>(columns.speedX), y, u1b::bufferText(frame, kSpeedFormat, {Arg::real(speed)}));
}

}  // namespace

void drawDuelPage(MenuKit& kit, const SlotBytes& slot) {
  auto& frame = kit.context().frame;
  std::array<std::int32_t, 5> unlocked{};   // the list the page builds on its stack: the indices of the class bytes that are 2 or more
  std::size_t listed = 0;
  for (std::int32_t i = 0; i < 5; ++i)
    if (slot.u8(0x58 + static_cast<std::size_t>(i)) >= 2) unlocked[listed++] = i;
  // A selection past the list (the ring counts the byte at slot 0x5D, the list the bytes at 0x58 to 0x5C: a save can make them disagree, D1930) shows challenge 0 here; whether the game's list holds 0 there is not checked.
  const std::uint32_t selection = kit.word(word::kSelH);
  const std::int32_t id = selection < listed ? unlocked[selection] : 0;
  const LayerSites layers{2, kDuelColours, kDuelSave, kDuelGauge, kDuelFade, kDuelRestore};
  layersSave(kit, layers);
  layersFade(kit, layers, pageFade(kit));
  const std::uint32_t name = duelName(kit, static_cast<std::uint32_t>(id));
  const std::int32_t width = kit.textWidth(0x289ED0, 8, name);
  shadowText(kit, 8, 0x289EF8, 0x289F04, 0x289F20, 0x190 - width / 2, 0xA0, name, 0xF8);
  const std::uint32_t wins = u1b::bufferText(frame, kWinsFormat, {Arg::number(slot.u8(0x36 + static_cast<std::size_t>(id)))});
  shadowText(kit, 7, 0x289F50, 0x289F5C, 0x289F78, 0x15E, 0xBA, wins);
  shadowText(kit, kFont, 0x289F80, 0x289F8C, 0x289FA8, 0x11C, 0xDA, exeText(kBestHeaderA));
  shadowText(kit, kFont, 0x289FD0, 0x289FDC, 0x289FF8, 0x1B3, 0xDA, timeText(kit, 0x289FC8, asInt(slot.u32(0x1F20 + static_cast<std::size_t>(id) * 8))));
  shadowText(kit, kFont, 0x28A000, 0x28A00C, 0x28A028, 0x133, 0xE8, exeText(kBestHeaderB));
  shadowText(kit, kFont, 0x28A050, 0x28A05C, 0x28A078, 0x1B3, 0xE8, timeText(kit, 0x28A048, asInt(slot.u32(0x1F1C + static_cast<std::size_t>(id) * 8))));
  const std::uint32_t course = kit.exeWord(kCourseTable + static_cast<std::uint32_t>(id) * 8);
  const std::uint32_t courseText = u1b::bufferText(frame, kCourseLineFormat, {Arg::text(exeText(kCourseNames + course * 0x24))});
  const std::int32_t courseWidth = kit.textWidth(0x28A0CC, 5, courseText);
  shadowText(kit, 5, 0x28A0E8, 0x28A0F4, 0x28A110, 0x194 - courseWidth / 2, 0x102, courseText);
  layersRestore(kit, layers);
  if (slot.u8(0x5D) >= 2) {   // more than one challenge: the two arrows with their rules, and "more"
    arrowsFade(kit, kDuelArrows);
    arrowsDraw(kit, kDuelArrows);
  }
  scanLines(kit, asInt(course));
}

void drawTaPage(MenuKit& kit, const SlotBytes& slot, std::int32_t kind) {
  auto& frame = kit.context().frame;
  std::array<std::int32_t, 14> courses{};   // the page's list: the indices of the 14 flags at slot 0x48 that are set
  std::size_t listed = 0;
  for (std::int32_t i = 0; i < 14; ++i)
    if (slot.u8(0x48 + static_cast<std::size_t>(i)) != 0) courses[listed++] = i;
  // A selection past the list (the ring counts the byte at slot 0x56, the list the flags: a save can make them disagree, D1932) shows course 0 here; whether the game's list holds 0 there is not checked.
  const std::uint32_t selection = kit.word(word::kSelH);
  const std::int32_t course = selection < listed ? courses[selection] : 0;
  // The course has a mark when it is one of the four the record's bytes at slot 0x60 + kind + 2 * n name.
  bool marked = false;
  for (std::size_t n = 0; n < 4; ++n) marked = marked || slot.u8(0x60 + static_cast<std::size_t>(kind) + 2 * n) == static_cast<std::uint8_t>(course);
  const bool second = kit.word(word::kTimer24) != 0;
  const std::int32_t fadeA = pageFade(kit);
  const std::int32_t fadeB = std::min(asInt(kit.word(word::kTimer18)), fadeA);
  const LayerSites layers{1, kTaLayers, kTaSave, kTaGauge, kTaFade, kTaRestore};
  layersSave(kit, layers);
  for (std::size_t layer = 0; layer < 5; ++layer) fadeLayer(kit, kTaFade[layer], kTaGauge[layer], kTaLayers[layer], kTaFadeIsSecond[layer] ? fadeB : fadeA);
  // The course's name (the first seven are the standard courses; the next seven carry the suffix).
  const std::uint32_t name = courseName(kit, static_cast<std::uint32_t>(course % 7));
  const std::int32_t titleWidth = kit.textWidth(0x28A5C0, 8, name);
  shadowText(kit, 8, 0x28A5DC, 0x28A5E8, 0x28A604, 0x190 - titleWidth / 2, 0x9B, name, 0xF8);
  if (course >= 7) {
    const std::int32_t width = kit.textWidth(0x28A61C, 8, name);
    shadowText(kit, 5, 0x28A63C, 0x28A648, 0x28A664, width / 2 + 0x19A, 0xA0, exeText(kSuffixFormat), 0xFA);
  }
  const std::uint32_t headingRef = exeText(second ? kTaHeadingB : kTaHeadingA);
  shadowText(kit, 5, second ? 0x28A8EC : 0x28A680, second ? 0x28A8FC : 0x28A68C, second ? 0x28A918 : 0x28A6A8, 0xCC, 0xB5, headingRef);
  if (!second && marked) {
    const std::uint32_t colour = kit.colour(0x28A6BC, 0xFA);
    kit.sprite(0x28A6DC, 0x46, 0x262, 0xC9, 0xFFFFFF, 1, colour);
  }
  const TaColumns& columns = second ? kTaB : kTaA;
  const std::size_t table = (second ? 0x2B0u : 0x710u) + 0x96Cu * static_cast<std::size_t>(kind) + 0x50u * static_cast<std::size_t>(course);
  const float scale = floatOf(kit.exeWord(second ? kSpeedScaleB : kSpeedScaleA));
  const std::int32_t length = static_cast<std::int16_t>(kit.exeWord(kCourseLengths + static_cast<std::uint32_t>(course % 7) * 0x24) >> 16);
  const float lengthTimesScale = static_cast<float>(length) * scale;
  for (std::int32_t row = 0; row < 5; ++row) taRow(kit, slot, columns, table, row, lengthTimesScale);
  layersRestore(kit, layers);
  // The arrows and the name of the table.
  arrowsFade(kit, kTaArrows);
  const std::uint32_t tableName = u1b::bufferText(frame, kTitleLineFormat, {Arg::text(stackCopyOfExeText(kTaTitles + static_cast<std::uint32_t>(kind) * 10))});
  const std::int32_t tableWidth = kit.textWidth(0x28ABFC, 5, tableName);
  shadowText(kit, 5, 0x28AC18, 0x28AC24, 0x28AC40, 0x190 - tableWidth / 2, 0x8C, tableName);
  arrowsDraw(kit, kTaArrows);
  scanLines(kit, course);
}

}  // namespace kamata::ui::menu::records_report
