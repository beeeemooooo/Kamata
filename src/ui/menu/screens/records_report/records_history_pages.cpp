// HISTORY, the page of screen 18 that shows one of the last races (`0x287AB0`) and the six pages of the race kinds it calls by the function table at `0x32E8F0` (`0x288110`, `0x288550`, `0x288A50`, `0x288E40`,
// `0x289108`, `0x2893A0`). Sites are the return addresses of the original's calls (jal address plus 8; checked against walks W19 and W20).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_page_parts.h"

namespace kamata::ui::menu::records_report {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

// The race records: 12 bytes from slot 0xB4 (byte 0 the kind in its low nibble and a class, a challenge or a mark in its high one, 1 the car, 2 the course, 3 the lap, place or result, 4 to 7 a time, 8 to 11 a count or a score).
constexpr std::uint32_t kHistoryKinds = 0x32E908, kHistoryMarks = 0x32E978, kHistoryClasses = 0x32E950, kHistoryHead = 0x32E9A0;
constexpr std::size_t kHistoryRecords = 0xB4;
constexpr int kHistoryColours[4] = {0xFB, 0xF6, 0xF8, 0xFC};
constexpr Site kHistorySave[4] = {0x287E34, 0x287E40, 0x287E4C, 0x287E58}, kHistoryGauge[4] = {0x287E68, 0x287E90, 0x287EB8, 0x287EE0}, kHistoryFade[4] = {0x287E80, 0x287EA8, 0x287ED0, 0x287EF8},
               kHistoryRestore[4] = {0x2880B8, 0x2880C4, 0x2880D0, 0x2880DC};
constexpr ArrowSites kHistoryArrows = {{0x287CB0, 0x287CC4}, {0x287CDC, 0x287D04}, {0x287CF4, 0x287D1C}, 0x287D2C, 0x287D54, 0x287D60, 0x287D80, 0x287D88, 0x287D94, 0x287DB8, 0x287DD0, 0x287DF4, {0x287E04, 0x287E14}};

// The sites of one shadowed text: its two colour fetches and the text call.
struct ShadowSites {
  Site front, back, text;
};
void shadowAt(MenuKit& kit, int font, const ShadowSites& sites, int x, int y, std::uint32_t ref, int frontColour = kColourShadowFront) {
  shadowText(kit, font, sites.front, sites.back, sites.text, x, y, ref, frontColour);
}
// A text centred on `centre` by its width (the game's signed halving).
void shadowCentred(MenuKit& kit, int font, Site widthSite, const ShadowSites& sites, int centre, int y, std::uint32_t ref, int frontColour = kColourShadowFront) {
  const std::int32_t width = kit.textWidth(widthSite, font, ref);
  shadowAt(kit, font, sites, centre - width / 2, y, ref, frontColour);
}
// A text of one executable format string, with no arguments.
std::uint32_t formatText(MenuKit& kit, std::uint32_t format) { return u1b::bufferText(kit.context().frame, format); }
// The place word of a Time Attack, trial or score record: "n" for the first five places, a fixed word otherwise.
std::uint32_t placeText(MenuKit& kit, std::uint32_t place) {
  return place < 5 ? u1b::bufferText(kit.context().frame, 0x334238, {Arg::number(static_cast<std::int32_t>(place + 1))}) : formatText(kit, 0x334260);
}

// The kind-0 page (`0x288110`): the class, the course with its number, the laps, the time and the car.
void drawHistoryKindZero(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  auto& frame = kit.context().frame;
  const std::uint32_t classText = className(kit, slot.u8(at) >> 4);
  const std::int32_t classWidth = kit.textWidth(0x2881A8, 8, classText);
  shadowText(kit, 8, 0x2881B4, 0x2881C4, 0x2881E0, 0xF2, 0xB6, classText, 0xF8);
  const std::uint32_t course = slot.u8(at + 2);
  const std::uint32_t number = slot.u32(at + 8) + 1;
  const std::uint32_t courseText = u1b::bufferText(frame, 0x32E9C0, {Arg::number(static_cast<std::int32_t>(number)), Arg::text(exeText(kCourseNames + (course % 7) * 0x24))});
  shadowText(kit, 5, 0x28823C, 0x288248, 0x288264, classWidth + 0xF6, 0xBC, courseText);
  if (course >= 7) shadowText(kit, 5, 0x288298, 0x2882A4, 0x2882C0, 0x1F6, 0xC6, formatText(kit, kSuffixFormat), 0xFA);
  shadowText(kit, 6, 0x2882D8, 0x2882E4, 0x288300, 0x140, 0xD7, formatText(kit, 0x32E9D0));
  const std::uint32_t lap = slot.u8(at + 3);
  const std::uint32_t lapText = lap == 0xE ? formatText(kit, 0x334230) : u1b::bufferText(frame, 0x334238, {Arg::number(static_cast<std::int32_t>(lap + 1))});
  shadowText(kit, 6, 0x288354, 0x288360, 0x28837C, 0x195, 0xD7, lapText);
  shadowText(kit, 6, 0x288394, 0x2883A0, 0x2883BC, 0x11E, 0xE6, formatText(kit, 0x32E9E0));
  const std::uint32_t timeWord = lap == 0xE ? formatText(kit, 0x32E9F0) : timeText(kit, 0x288404, asInt(slot.u32(at + 4)));
  shadowText(kit, 6, 0x288410, 0x288420, 0x288440, 0x195, 0xE6, timeWord);
  shadowText(kit, 6, 0x28845C, 0x288468, 0x288484, 0x164, 0xF5, formatText(kit, 0x334240));
  shadowText(kit, 6, 0x2884C0, 0x2884CC, 0x2884E8, 0x195, 0xF5, u1b::bufferText(frame, kItemFormat, {Arg::text(exeText(0x304B90 + static_cast<std::uint32_t>(slot.u8(at + 1)) * 0x18))}));
  scanLines(kit, static_cast<std::int32_t>(course % 7));
}

// Kind 1, the duel (`0x288550`): the challenge's name, its course, then the result and the two times.
void drawHistoryDuel(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  const std::uint32_t id = slot.u8(at) >> 4;
  shadowCentred(kit, 8, 0x2886CC, {0x2886F4, 0x288700, 0x28871C}, 0x190, 0xB3, duelName(kit, id), 0xF8);
  const std::uint32_t course = kit.exeWord(kCourseTable + id * 8);
  shadowCentred(kit, 5, 0x288770, {0x28878C, 0x288798, 0x2887B4}, 0x194, 0xCC, courseName(kit, course));
  shadowAt(kit, 6, {0x2887BC, 0x2887C8, 0x2887E4}, 0x140, 0xE2, exeText(0x32E9D0));
  const std::uint32_t result = slot.u8(at + 3);
  shadowAt(kit, 6, {0x28882C, 0x288840, 0x28885C}, 0x196, 0xE2, formatText(kit, result == 0 ? 0x334250 : 0x334258));
  shadowAt(kit, 6, {0x288864, 0x288870, 0x28888C}, 0x11E, 0xF1, exeText(0x32E9E0));
  shadowAt(kit, 6, {0x2888E8, 0x2888FC, 0x288918}, 0x196, 0xF1, result == 2 ? formatText(kit, 0x32EA50) : timeText(kit, 0x2888DC, asInt(slot.u32(at + 4))));
  shadowAt(kit, 6, {0x288920, 0x28892C, 0x288948}, 0x10E, 0x100, exeText(0x32EA60));
  shadowAt(kit, 6, {0x2889A4, 0x2889B0, 0x2889CC}, 0x196, 0x100, result == 2 ? formatText(kit, 0x32EA50) : timeText(kit, 0x288998, asInt(slot.u32(at + 8))));
  scanLines(kit, asInt(course));
}

// Kind 2, a Time Attack lap record (`0x288A50`): the course, the best lap time and the time of the whole race, and the place.
void drawHistoryTimeAttack(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  const std::uint32_t course = slot.u8(at + 2);
  shadowCentred(kit, 8, 0x288AF8, {0x288B10, 0x288B1C, 0x288B38}, 0x194, 0xB5, courseName(kit, course % 7), 0xF8);
  if (course >= 7) shadowCentred(kit, 5, 0x288B70, {0x288B88, 0x288B94, 0x288BB0}, 0x194, 0xC8, formatText(kit, kSuffixFormat), 0xFA);
  shadowAt(kit, 6, {0x288BC0, 0x288BCC, 0x288BE8}, 0x121, 0xDE, exeText(0x32E9E0));
  const std::int32_t count = asInt(slot.u32(at + 8));
  shadowAt(kit, 6, {0x288C34, 0x288C40, 0x288C5C}, 0x199, 0xDE, count > 0 ? timeText(kit, 0x288C0C, asInt(slot.u32(at + 4))) : formatText(kit, 0x32E9F0));
  shadowAt(kit, 6, {0x288C6C, 0x288C78, 0x288C94}, 0x111, 0xED, exeText(0x32EA60));
  shadowAt(kit, 6, {0x288CE0, 0x288CEC, 0x288D08}, 0x199, 0xED, count > 0 ? timeText(kit, 0x288CC4, count) : formatText(kit, 0x32E9F0));
  shadowAt(kit, 6, {0x288D18, 0x288D24, 0x288D40}, 0x143, 0xFC, exeText(0x32E9D0));
  shadowAt(kit, 6, {0x288DA4, 0x288DB0, 0x288DCC}, 0x199, 0xFC, placeText(kit, slot.u8(at + 3)));
  scanLines(kit, static_cast<std::int32_t>(course % 7));
}

// Kind 3, a score (`0x288E40`): the course and a number with thousands separators.
void drawHistoryScore(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  auto& frame = kit.context().frame;
  const std::uint32_t course = slot.u8(at + 2);
  shadowCentred(kit, 8, 0x288EE8, {0x288F00, 0x288F0C, 0x288F28}, 0x194, 0xC1, courseName(kit, course % 7), 0xF8);
  if (course >= 7) shadowCentred(kit, 5, 0x288F60, {0x288F78, 0x288F84, 0x288FA0}, 0x194, 0xD4, formatText(kit, kSuffixFormat), 0xFA);
  const std::int32_t score = asInt(slot.u32(at + 8));
  const std::uint32_t scoreText = score > 999999
      ? u1b::bufferText(frame, 0x32EA70, {Arg::number(score / 1000000), Arg::number((score / 1000) % 1000), Arg::number(score % 1000)})
      : u1b::bufferText(frame, 0x32EA90, {Arg::number(score / 1000), Arg::number(score % 1000)});
  shadowCentred(kit, 6, 0x28904C, {0x289068, 0x289074, 0x289090}, 0x194, 0xEC, scoreText);
  scanLines(kit, static_cast<std::int32_t>(course % 7));
}

// Kind 4 (`0x289108`): a fixed title, a number, a time and the place.
void drawHistoryTrial(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  auto& frame = kit.context().frame;
  shadowCentred(kit, 8, 0x289158, {0x289174, 0x289180, 0x28919C}, 0x190, 0xBA, formatText(kit, 0x32EAB0), 0xF8);
  shadowAt(kit, 6, {0x2891AC, 0x2891B8, 0x2891D4}, 0x166, 0xDE, exeText(0x334268));
  shadowAt(kit, 6, {0x28920C, 0x289218, 0x289234}, 0x199, 0xDE, u1b::bufferText(frame, kNumberFormat, {Arg::number(asInt(slot.u32(at + 8)))}));
  shadowAt(kit, 6, {0x289244, 0x289250, 0x28926C}, 0x10F, 0xED, exeText(0x32EA60));
  shadowAt(kit, 6, {0x289288, 0x289294, 0x2892B0}, 0x199, 0xED, timeText(kit, 0x289280, asInt(slot.u32(at + 4))));
  shadowAt(kit, 6, {0x2892C0, 0x2892CC, 0x2892E8}, 0x141, 0xFC, exeText(0x32E9D0));
  shadowAt(kit, 6, {0x28933C, 0x289348, 0x289364}, 0x199, 0xFC, placeText(kit, slot.u8(at + 3)));
  scanLines(kit, 0);
}

// Kind 5 (`0x2893A0`): a fixed title and a fixed line, two times and a result word.
void drawHistoryPacMan(MenuKit& kit, const SlotBytes& slot, std::size_t at) {
  auto& frame = kit.context().frame;
  shadowCentred(kit, 8, 0x2893EC, {0x289408, 0x289414, 0x289430}, 0x190, 0xB5, formatText(kit, 0x334270), 0xF8);
  shadowCentred(kit, 5, 0x289454, {0x289470, 0x28947C, 0x289498}, 0x194, 0xC8, u1b::bufferText(frame, kItemFormat, {Arg::text(exeText(0x3052B0))}));
  shadowAt(kit, 6, {0x2894A8, 0x2894B4, 0x2894D0}, 0x122, 0xDE, exeText(0x32E9E0));
  const std::int32_t first = asInt(slot.u32(at + 4)), second = asInt(slot.u32(at + 8));
  shadowAt(kit, 6, {0x289530, 0x28953C, 0x289558}, 0x199, 0xDE, first == 0 ? formatText(kit, 0x32E9F0) : timeText(kit, 0x289524, first));
  shadowAt(kit, 6, {0x289568, 0x289574, 0x289590}, 0x112, 0xED, exeText(0x32EA60));
  shadowAt(kit, 6, {0x2895DC, 0x2895E8, 0x289604}, 0x199, 0xED, second == 0 ? formatText(kit, 0x32E9F0) : timeText(kit, 0x2895D0, second));
  shadowAt(kit, 6, {0x289614, 0x289620, 0x28963C}, 0x144, 0xFC, exeText(0x32E9D0));
  shadowAt(kit, 6, {0x289684, 0x289690, 0x2896AC}, 0x199, 0xFC, formatText(kit, slot.u8(at + 3) != 0 ? 0x334280 : 0x334278));
  scanLines(kit, 2);
}

// The frame's second line: a mark by the high nibble for kind 0, a class for kind 2; the width of "page / races" and the kind's name places it.
void secondLine(MenuKit& kit, std::uint32_t kind, std::uint32_t high, std::int32_t headWidth) {
  auto& frame = kit.context().frame;
  if (kind == 0) {
    const std::uint32_t mark = high == 0xF ? 2 : (high % 5 != 0 ? 1 : 0);
    shadowText(kit, 5, 0x287FEC, 0x287FF8, 0x288014, headWidth + 0xDA, 0x9E, u1b::bufferText(frame, kTitleLineFormat, {Arg::text(stackCopyOfExeText(kHistoryMarks + mark * 12))}));
  } else if (kind == 2) {
    shadowText(kit, 5, 0x288050, 0x28805C, 0x288078, headWidth + 0xDA, 0x9E, u1b::bufferText(frame, kTitleLineFormat, {Arg::text(stackCopyOfExeText(kHistoryClasses + high * 12))}));
  }
}

}  // namespace

bool drawHistoryPage(MenuKit& kit, const SlotBytes& slot) {
  auto& frame = kit.context().frame;
  const std::uint32_t selection = std::min<std::uint32_t>(kit.word(word::kSelH), kMaxRaces - 1);
  const std::size_t at = kHistoryRecords + selection * 12;
  const std::uint32_t kind = slot.u8(at) & 0xF, high = slot.u8(at) >> 4;
  if (kind > 5) return false;   // the function table holds six pages; a kind above that is not a record the game writes
  arrowsFade(kit, kHistoryArrows);   // the arrows come first, with this page's own sites
  arrowsDraw(kit, kHistoryArrows);
  const LayerSites layers{1, kHistoryColours, kHistorySave, kHistoryGauge, kHistoryFade, kHistoryRestore};
  layersSave(kit, layers);
  layersFade(kit, layers, pageFade(kit));
  // "page / races" and the kind's name; the races are the half at slot 0x24.
  const std::int32_t races = static_cast<std::int32_t>(slot.u8(0x24) | slot.u8(0x25) << 8);
  const std::uint32_t head = u1b::bufferText(frame, kHistoryHead, {Arg::number(races - static_cast<std::int32_t>(selection)), Arg::text(stackCopyOfExeText(kHistoryKinds + kind * 12))});
  const std::int32_t headWidth = kit.textWidth(0x287F40, 6, head);
  shadowText(kit, 6, 0x287F4C, 0x287F58, 0x287F74, 0xD2, 0x9C, head);
  secondLine(kit, kind, high, headWidth);
  switch (kind) {
    case 0: drawHistoryKindZero(kit, slot, at); break;
    case 1: drawHistoryDuel(kit, slot, at); break;
    case 2: drawHistoryTimeAttack(kit, slot, at); break;
    case 3: drawHistoryScore(kit, slot, at); break;
    case 4: drawHistoryTrial(kit, slot, at); break;
    default: drawHistoryPacMan(kit, slot, at); break;
  }
  layersRestore(kit, layers);
  return true;
}

}  // namespace kamata::ui::menu::records_report
