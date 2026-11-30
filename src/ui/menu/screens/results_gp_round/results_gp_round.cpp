#include "ui/menu/screens/results_gp_round/results_gp_round.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <string>

#include "core/convert.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;
namespace race = kit::ext::race;
namespace runner = kit::ext::runner;

namespace {

// The table the function copies onto its stack (0x32C6F8): the two id lists, then the texts, which the game lays on its stack in slots of ten bytes (the oracle's addresses are ten apart) from the strings the table
// holds: NEXT, an empty slot, REPLAY, QUIT GP; YES, NO and two empty slots.
constexpr std::uint32_t kListTable = 0x32C6F8, kConfirmTexts = 0x32C740;
constexpr std::array<std::uint32_t, 4> kListTexts = {0x32C718, 0x32C722, 0x32C72C, 0x32C736};
constexpr std::uint32_t kTextRetry = 0x333F60, kTextNextRound = 0x32C768, kTextRound = 0x32C790, kTextResult = 0x333F70, kTextRetire = 0x333F78, kTextQuit = 0x32C848;
constexpr std::uint32_t kTextTotalNone = 0x32C820, kTextTotal = 0x32C7F8, kCourseLengths = 0x30527E, kClassNames = 0x305558, kCourseNames = 0x305268, kRoundLimits = 0x3054B8;
constexpr std::uint32_t kHandlerMenus = 0x50001;
constexpr std::uint32_t kTextNumber = 0x333F80, kTextFirst = 0x333FA0, kTextSecond = 0x333F98, kTextThird = 0x333F88, kTextOther = 0x333F90;   // "%d", "%dst", "%dnd", "%drd", "%dth" (K8 H4)
constexpr std::uint32_t kLetterAdvance = 0x309130;   // the 3D letters' advances, font 0: 0x5F floats from the space
constexpr std::uint32_t kTextLap = 0x32C7A0, kTextLapNone = 0x32C7D0;   // a lap row: run ("%d", the time, the speed) and not run (its number) (K8 R8)
constexpr std::uint32_t kLapFeet = 0x333670, kTotalFeet = 0x333674;   // the course length's scale to feet: a lap row's (gp - 0x7000) and the total's (gp - 0x6FFC)

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }
using core::consoleQuotient;   // the console's divide (core/convert.h)

std::uint32_t byteWord(int v) { return static_cast<std::uint32_t>(v) & 0xFFu; }
int signedByte(int v) { return static_cast<std::int8_t>(v & 0xFF); }

}  // namespace

// 0x26A990(1, class): the class line in its box (shared by the race-side results pages).
void classBox(MenuKit& kit, std::int32_t classWord, Site lineSite) {
  const std::uint32_t boxColour = kit.colour(0x26A9B0, 0xFB);
  const std::uint32_t plate = race::titlePlate(kit) + 1;   // K8 R7: the race's title plate, which the box shows (kit data for the builder: `extra[0]`, plate + 1)
  race::helper(kit, 0x26A9CC, 0x252CC0, {0x10F, 0x78, 10, 0, 0, boxColour}).extra[0] = plate;   // the box (inline packet, not logged; site: its kick's)
  race::send(kit, 0x26A9EC, race::kSendPlate, plate);
  const std::uint32_t className = exeText(kit.exeWord(kClassNames + static_cast<std::uint32_t>(classWord) * 4));
  const int classWidth = kit.textWidth(0x26AA24, 0x13, className);
  kit.text(0x26AA50, 0x13, 0x140 - classWidth / 2, 0x26, className, 0x80E0E0E0);
  race::send(kit, 0x26AA68, race::kSendPacket0 + 4 * 3);
  const std::uint32_t a = kit.colour(0x26AA78, 0xF3), b = kit.colour(0x26AA84, 0xF3);
  gradientLine(kit, lineSite, 0x50, 0x23, 0x230, 0x23, a, b, 0xFFFFFF);   // the line's site is the caller's (W9: inside 0x26B3B0's code; W25: inside 0x2706E0's)
}

// 0x26AAC0(ids, texts): the choice list drawn at the left, the cursor's bracket under it and its eased width. `ids[i]` is the value of the block's selection word (0x1E30830) that picks item i, -1 for an item that
// cannot be picked; `texts[i]` its text word.
void choiceList(MenuKit& kit, const std::array<std::int32_t, 4>& ids, const std::array<std::uint32_t, 4>& texts) {
  if (ids[1] == -1 && ids[2] == -1 && ids[3] == -1) hintSet(kit, 0x26AB20, 0xB);
  else hintSet(kit, 0x26AB30, 8);
  const std::int32_t selected = static_cast<std::int32_t>(kit.word(word::kSelV));
  int y = 200, y2 = 0x66;
  for (int i = 0; i < 4; ++i) {
    const int at = i < 2 ? y2 : y;
    const std::uint32_t colour = kit.colour(0x26AC0C, selected == ids[static_cast<std::size_t>(i)] ? 0xE8 : 0xEB);
    kit.text(0x26AC2C, 0x13, 0x2E, at, texts[static_cast<std::size_t>(i)], colour);
    y += 0x1C;
    y2 += 0x1C;
  }
  kit::ext::race::send(kit, 0x26AC5C, kit::ext::race::kSendPacket0 + 4 * 3);   // K8 R7: the sends that close the list's batches (not logged)
  kit.word(word::kCounter) += 1;
  int index = 0;
  if (selected != ids[0]) {
    do {
      ++index;
      if (selected == ids[static_cast<std::size_t>(index)]) break;
    } while (index < 3);
  }
  const int base = index * 0x1C;
  const int rowY = index < 2 ? base + 0x66 : base + 200;
  kit.sprite(0x26AD04, 0xAA, 0xC, rowY, 0xFFFFFF, 1, kit.colour(0x26ACE4, 0xEB));
  kit.colourSave(0x26AD10, 4, 0xEB);
  const int counter = static_cast<int>(kit.word(word::kCounter));
  kit.colourFade(0x26AD40, 0xEB, signedByte(f2i(127.0f - kit.gauge(0x26AD20, counter, 0x12, 0x7F))));
  const int width = kit.textWidth(0x26AD54, 0x13, texts[static_cast<std::size_t>(index)]);
  const int eased = f2i(kit.gauge(0x26AD64, counter, 0x12, width));
  const int barY = index < 2 ? base + 0x62 : base + 0xC4;
  const std::uint32_t barColour = kit.colour(0x26AD80, 0xEB);
  kit.spriteWidth(0x26AD9C, 0xA6, 0x23, barY, eased + 0xC, barColour);
  const std::uint32_t endColour = kit.colour(0x26ADA4, 0xEB);
  kit.sprite(0x26ADC4, 0xA8, eased + 0x2F, barY, 0xFFFFFF, 1, endColour);
  kit.colourRestore(0x26ADD0, 4, 0xEB);
  kit::ext::race::send(kit, 0x26ADE8, kit::ext::race::kSendPacket0);
}

namespace {

// 0x277860(course, -1, -1, -1, -1): the scan lines over the page (a gradient line every fourth row), the course's picture at the lower left, and the wash. The calls with the other four arguments and the tiled
// backdrop (the fifth argument 0) are not made by this page (the walk's calls pass -1).
void scanlines(MenuKit& kit, std::int32_t course) {
  race::helper(kit, 0x2778B4, 0x25A110, {0xF6, 0xA8, 0x1A3, 0xCE});   // K8 R7: the oval (an inline packet, not logged)
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(0x2778C0, 0x80), b = kit.colour(0x2778CC, 0x80);
    gradientLine(kit, 0x2778F0, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  if (-1 < course) {
    const std::int32_t alpha = 0x33;   // the first picture's alpha when the second argument is negative
    kit.sprite(0x277978, course % 7 + 0x22, 0xE0, 0x46, 0xFFFFFF, 1, static_cast<std::uint32_t>(alpha << 24) | 0x808080u);
    const std::uint32_t slot = race::kSendCourse0 + 4 * static_cast<std::uint32_t>(course % 7 + 7);   // K8 R7: the course file's upload, sent twice (not logged)
    race::send(kit, 0x2779B4, slot);
    race::send(kit, 0x2779DC, slot);
  }
  const std::uint32_t wash = kit.colour(0x277C7C, 0x81);
  kit.fill(0x277C94, 0x1D6AC90, 0, 0, 0x280, 0x1C0, wash, 0xFFFFFF, 1);
}

}  // namespace

void resultsBackdrop(MenuKit& kit, std::int32_t course) { scanlines(kit, course); }

void confirmBox(MenuKit& kit, Site tailSite) {
  constexpr std::uint32_t kConfirmQuestion = 0x32C6A0, kTextYes = 0x333F48, kTextNo = 0x333F50, kRectResults = 0x1D6AC70;
  hintSet(kit, 0x26AE60, 8);
  const std::int32_t selected = static_cast<std::int32_t>(kit.word(word::kSelV));
  kit.text(0x26AE88, 0x12, 0x137, 0x89, exeText(kConfirmQuestion), kit.colour(0x26AE70, 0xFB));
  kit.text(0x26AEC0, 0x13, 0x16E, 0xAB, exeText(kTextYes), kit.colour(0x26AEA8, selected == 0 ? 0xF8 : 0xFB));
  kit.text(0x26AEF4, 0x13, 0x175, 0xC5, exeText(kTextNo), kit.colour(0x26AEDC, selected != 1 ? 0xFB : 0xF8));
  race::send(kit, 0x26AF14, race::kSendPacket0 + 4 * 3);
  kit.sprite(0x26AF54, 0xAA, 0x156, selected * 0x18 + 0xAB, 0xFFFFFF, 1, kit.colour(0x26AF34, 0xEB));
  race::send(kit, 0x26AF68, race::kSendPacket0);
  race::helper(kit, 0x26AF84, 0x25A110, {200, 0x78, 0x189, 0xBB});
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(0x26AF90, 0x80), b = kit.colour(0x26AF9C, 0x80);
    gradientLine(kit, 0x26AFC0, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  kit.fill(tailSite, kRectResults, 0, 0, 0x280, 0x1C0, kit.colour(0x26AFF0, 0x81), 0xFFFFFF, 1);   // a tail call: the caller's return address is its site
}

namespace {

// What the page works out of the race and the record before it draws.
struct RoundInfo {
  std::int32_t modeLaps = 0;
  bool finished = false;
  std::int32_t place = 0;
  bool retired = false;
  std::int32_t placeShown = 0;
  std::int32_t round = 0;
  std::int32_t classWord = 0;
  std::int32_t chances = 0;
  std::int32_t limit = 0;
};

// The two lists the page holds (the game builds them on its stack): ids, then texts a slot of ten bytes each.
struct RoundLists {
  std::array<std::int32_t, 4> ids{}, idsConfirm{};
  std::array<std::uint32_t, 4> texts{}, textsConfirm{};
};

RoundInfo readRoundInfo(MenuKit& kit) {
  const RaceFacts& race = kit.state().race;
  RoundInfo info;
  info.modeLaps = static_cast<std::int32_t>(race.modeSub) - 1;
  info.finished = static_cast<std::int32_t>(race.lapCount) == info.modeLaps;
  // The place in 3D letters: "Retire" when the player's place is the unfinished race's or the laps are not all run; otherwise the ordinal (1st, 2nd...), which is not walked.
  info.place = static_cast<std::int32_t>(info.finished ? race.finishPosition : race.position);
  info.retired = info.place == static_cast<std::int32_t>(race.position) || info.modeLaps < static_cast<std::int32_t>(race.lapCount);
  info.placeShown = info.place + 1;
  info.round = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14E));
  info.classWord = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A));
  info.chances = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D140));
  info.limit = static_cast<std::int32_t>(kit.exeWord(kRoundLimits + static_cast<std::uint32_t>(info.round) * 4 + static_cast<std::uint32_t>(info.classWord) * 0x10));
  return info;
}

// The game copies a table of the executable onto its stack (0x32C6F8: the two id lists, then the texts, ten bytes a slot); the page then blanks the choices the race does not offer.
void fillRoundLists(MenuKit& kit, const RoundInfo& info, RoundLists& lists) {
  const RaceFacts& race = kit.state().race;
  const std::int32_t modeLaps = info.modeLaps, placeShown = info.placeShown, round = info.round, classWord = info.classWord, chances = info.chances, limit = info.limit;
  std::array<std::int32_t, 4>& ids = lists.ids;
  std::array<std::int32_t, 4>& idsConfirm = lists.idsConfirm;
  std::array<std::uint32_t, 4>& texts = lists.texts;
  std::array<std::uint32_t, 4>& textsConfirm = lists.textsConfirm;
  for (std::uint32_t i = 0; i < 4; ++i) {
    ids[i] = static_cast<std::int32_t>(kit.exeWord(kListTable + i * 4));
    idsConfirm[i] = static_cast<std::int32_t>(kit.exeWord(kListTable + 0x10 + i * 4));
    texts[i] = stackSlotText(kListTexts[i], i * 10);
    textsConfirm[i] = stackSlotText(kConfirmTexts + i * 10, i * 10);
  }
  if (limit < placeShown) {
    if (chances < 1) {
      texts[3] = stackSlotText(kExeTextSpace, 30);
      ids[3] = -1;
    } else {
      texts[0] = stackSlotText(kTextRetry, 0);
    }
    if (modeLaps < static_cast<std::int32_t>(race.lapCount)) {
      texts[2] = stackSlotText(kExeTextSpace, 20);
      ids[2] = -1;
      if (ids[3] == 2) ids[2] = -1, ids[3] = 1;
    }
  } else if (round < 3 && classWord != 4) {
    texts[0] = stackSlotText(kTextNextRound, 0);
  } else if (round == 3 || classWord == 4) {
    texts[3] = stackSlotText(kExeTextSpace, 30);
    ids[3] = -1;
  }
  if (0 < static_cast<std::int32_t>(kit.word(word::kTimer20))) {
    ids[3] = -1;
    ids[2] = -1;
    ids[0] = -1;
    ids[1] = -1;
  }
  if (static_cast<std::int32_t>(kit.word(word::kTimer20)) < 0x12) {
    idsConfirm = {-1, -1, -1, -1};
  }
}

// The standings' loading: "NOW LOADING..." and a spinner character (the four of `0x333F68`, one a quarter of the frame counter along) at the foot, and the screen's fade to black.
void drawLoadingNotice(MenuKit& kit) {
  const std::int32_t quarter = static_cast<std::int32_t>(kit.word(word::kFrame)) / 4;
  const std::uint32_t spinner = kit.exeByte(0x333F68 + static_cast<std::uint32_t>(quarter % 4));   // "|\-/"
  const std::uint32_t loading = u1b::bufferText(kit.context().frame, 0x32C778, {u1b::FormatArg::number(static_cast<std::int32_t>(spinner))});   // "NOW LOADING...%c"
  kit.text(0x26B738, 0xD, 0x1A4, 0x13D, loading, kit.colour(0x26B720, 0xFB));
  race::send(kit, 0x26B758, race::kSendPacket0 + 4 * 1);
  race::helper(kit, 0x26B774, 0x21E968, {0, 0, 0, 0x80});
}

// The two rules across the page and the RESULT text.
void drawResultsRules(MenuKit& kit) {
  {
    const std::uint32_t a = kit.colour(0x26B7B0, 0xF3), b = kit.colour(0x26B7BC, 0xF3);
    gradientLine(kit, 0x26B7E0, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  }
  {
    const std::uint32_t a = kit.colour(0x26B7E8, 0xF3), b = kit.colour(0x26B7F4, 0xF3);
    gradientLine(kit, 0x26B818, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);
  }
  const std::uint32_t resultColour = kit.colour(0x26B864, 0xFB);
  kit.text(0x26B87C, 0x11, 0x109, 0x78, exeText(kTextResult), resultColour);
  race::send(kit, 0x26B89C, race::kSendPacket0 + 4 * 3);   // K8 R7: the sends that close the page's batches (not logged)
}

// The place, in 3D letters: "Retire" while the race is not finished (the place word is the car count, or the laps are not all run); otherwise the ordinal (K8 H4, walk W9c): "%d" into the buffer, whose first
// character's advance (`0x259680(0, c - 0x20)`: the letters' advance table `0x309130`, a float made an int) places the letters; a round passed draws the number alone first (0xB000), then "%dst", "%dnd", "%drd" or
// "%dth" (0xB300).
void drawPlaceAndRound(MenuKit& kit, const RoundInfo& info) {
  const RaceFacts& race = kit.state().race;
  const std::int32_t place = info.place, placeShown = info.placeShown, round = info.round, limit = info.limit;
  if (info.retired) {
    letters3d(kit, 0x26B938, u1b::bufferText(kit.context().frame, kTextRetire), 0xB300, 368.0f, 131.0f, kit.exeReal(0x33365C), false);
  } else {
    const std::string digits = std::to_string(placeShown);   // the format 0x333F80 is "%d": its first character is the number's first digit
    const auto advance = [&]() { return static_cast<float>(f2i(kit.exeReal(kLetterAdvance + static_cast<std::uint32_t>(digits[0] - 0x20) * 4))); };
    if (placeShown - 1 < limit) letters3d(kit, 0x26B9DC, u1b::bufferText(kit.context().frame, kTextNumber, {u1b::FormatArg::number(placeShown)}), 0xB000, advance() * kit.exeReal(0x333660) + 360.0f, 131.0f, kit.exeReal(0x333664), false);
    const std::uint32_t suffix = place == 0 ? kTextFirst : place == 1 ? kTextSecond : place == 2 ? kTextThird : kTextOther;
    letters3d(kit, 0x26BA84, u1b::bufferText(kit.context().frame, suffix, {u1b::FormatArg::number(placeShown)}), 0xB300, advance() * kit.exeReal(0x333668) + 360.0f, 131.0f, kit.exeReal(0x33366C), false);
  }
  const std::uint32_t roundText = u1b::bufferText(kit.context().frame, kTextRound, {u1b::FormatArg::number(round + 1), u1b::FormatArg::text(exeText(kCourseNames + race.course * 0x24))});
  kit.text(0x26BB14, 0xF, 0xC9, 0x54, roundText, 0x80E0E0E0);
  race::send(kit, 0x26BB34, race::kSendPacket0 + 4 * 1);
}

// The lap rows and the total, fading in (the page's second fade).
void drawLapTable(MenuKit& kit, const RoundInfo& info) {
  const RaceFacts& race = kit.state().race;
  const std::int32_t modeLaps = info.modeLaps;
  const bool finished = info.finished;
  kit.colourSave(0x26BB48, 0, 0xF3);
  kit.colourFade(0x26BB7C, 0xF3, signedByte(f2i(kit.gauge(0x26BB64, static_cast<int>(kit.word(word::kTimer20)), 0x12, 0x7F))));
  const std::int32_t lapCount = static_cast<std::int32_t>(race.lapCount);
  const std::int32_t length = static_cast<std::int16_t>(kit.exeHalf(kCourseLengths + race.course * 0x24));
  // The lap rows (K8 R8, walk W16): one a lap of the race, 15 rows apart, the block centred on the lap count (`15 i - (3 laps - 0xBB)`). A lap run shows its time in minutes, seconds and thousandths and its
  // speed (the course's length in feet by the time, per hour: "%3.3f"); a lap not run, its number alone (0x32C7D0).
  std::int32_t rows = 0;
  for (; rows < lapCount; ++rows) {
    std::uint32_t text;
    if (rows < modeLaps) {
      // The game reads the block unbounded; the host lends its first 64 words (a race has at most 99 laps, the Grand Prix 3 to 5): a row past them reads the last.
      const std::int32_t time = static_cast<std::int32_t>(race.lapTimes[std::min(static_cast<std::size_t>(rows), race.lapTimes.size() - 1)]);
      const std::int32_t seconds = time / 1000;
      const float speed = consoleQuotient(static_cast<float>(length) * kit.exeReal(kLapFeet), static_cast<float>(time)) / 5280.0f;
      text = u1b::bufferText(kit.context().frame, kTextLap,
                             {u1b::FormatArg::number(rows + 1), u1b::FormatArg::number(seconds / 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(time % 1000), u1b::FormatArg::real(speed)});
    } else {
      text = u1b::bufferText(kit.context().frame, kTextLapNone, {u1b::FormatArg::number(rows + 1)});
    }
    const std::uint32_t colour = kit.colour(0x26BD08, 0xF3);
    kit.text(0x26BD24, 0x12, 0xF3, rows * 0xF - (lapCount * 3 - 0xBB), text, colour);
  }
  {
    std::uint32_t total;
    if (finished) {   // TOTAL, the race time in minutes, seconds and thousandths, and the average speed (laps by the course's length in feet, per hour)
      const std::int32_t seconds = static_cast<std::int32_t>(race.raceTime) / 1000;
      const float feet = static_cast<float>(lapCount * length) * kit.exeReal(kTotalFeet);
      const float speed = consoleQuotient(feet, static_cast<float>(race.raceTime)) / 5280.0f;
      total = u1b::bufferText(kit.context().frame, kTextTotal,
                              {u1b::FormatArg::number(seconds / 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(static_cast<std::int32_t>(race.raceTime) % 1000), u1b::FormatArg::real(speed)});
    } else {
      total = exeText(kTextTotalNone);
    }
    const std::uint32_t colour = kit.colour(0x26BEDC, 0xF3);
    kit.text(0x26BEF4, 0x12, 0xF6, (rows + 1) * 0xF - (lapCount * 3 - 0xB5), total, colour);
  }
  kit.colourRestore(0x26BF00, 0, 0xF3);
}

// The QUIT text, fading out.
void drawQuitText(MenuKit& kit) {
  kit.colourSave(0x26BF0C, 0, 0xF3);
  kit.colourFade(0x26BF44, 0xF3, signedByte(f2i(127.0f - kit.gauge(0x26BF24, static_cast<int>(kit.word(word::kTimer20)), 0x12, 0x7F))));
  {
    const std::uint32_t colour = kit.colour(0x26BF94, 0xF3);
    kit.text(0x26BFAC, 0x14, 0x153, 200, exeText(kTextQuit), colour);
    race::send(kit, 0x26BFCC, race::kSendPacket0 + 4 * 3);
  }
  kit.colourRestore(0x26BFE0, 0, 0xF3);
}

}  // namespace

int drawResultsRound(MenuKit& kit) {
  const std::uint32_t state = kit.word(word::kState);
  if (kit.state().outside[outside_word::kFlowHandler] == kHandlerMenus) return kNotWalkedOverMenus;   // the same page drawn over the menus (the ending's replay)
  const RoundInfo info = readRoundInfo(kit);
  RoundLists lists;
  fillRoundLists(kit, info, lists);

  classBox(kit, info.classWord, 0x26B684);
  kit.infoLine(0x26B68C, kit.word(word::kTextId));
  kit.picture();

  if (state == 0x10) {   // the standings' choice (SAVE?): the page is the confirm box `0x26AE20` alone
    confirmBox(kit, 0x26B6B0);
    return 0;
  }
  if (state == 0xE) drawLoadingNotice(kit);
  if (kit.word(word::kTimer20) == 0) choiceList(kit, lists.ids, lists.texts);
  if (kit.word(word::kTimer20) == 0x12) choiceList(kit, lists.idsConfirm, lists.textsConfirm);
  drawResultsRules(kit);
  drawPlaceAndRound(kit, info);
  drawLapTable(kit, info);
  drawQuitText(kit);
  scanlines(kit, static_cast<std::int32_t>(kit.state().race.course));
  return 0;
}

MenuResult stepResultsGpRound(MenuKit& kit, std::size_t row) {
  (void)row;
  const int reason = drawResultsRound(kit);
  if (reason != 0) return unportedScreen(255, 255, kit.word(word::kState), static_cast<std::uint32_t>(reason));
  return MenuResult{};
}

}  // namespace kamata::ui::menu
