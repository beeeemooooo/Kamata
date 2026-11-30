#include "ui/menu/screens/results_trial99/trial99_table.h"

#include <algorithm>
#include <algorithm>
#include <array>
#include <string_view>

#include "career/rules/trial_rank.h"
#include "core/convert.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/entry_text.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::trial99_table {

namespace u1b = kit::ext::u1b;
namespace race = kit::ext::race;
namespace entry = kit::ext::entry;

namespace {

// The strings of the pages (the executable's): the title lines, the run's laps, the place's formats (1ST, 2ND, 3RD, the others TH), the prompt, OK, the name's format and the table's.
constexpr std::uint32_t kTextCongratulations = 0x32C9F0, kTextNewRecord = 0x32C9D8, kFormatLaps = 0x32CB68, kFormatFirst = 0x334010, kFormatSecond = 0x334008, kFormatThird = 0x333FF8, kFormatOther = 0x334000,
                        kTextEnterName = 0x32CA18, kTextOk = 0x333FB8, kFormatName = 0x334018, kTextTableTitle = 0x32CB78, kFormatPlace = 0x334020, kFormatTableLaps = 0x334050, kFormatClock = 0x32CB28,
                        kFormatSpeed = 0x32CB90;
constexpr std::uint32_t kRatioToSpeed = 0x3336D4;   // the executable's float that turns distance / time into the table's speed (681.8)
constexpr std::uint32_t kHelperLetter = 0x258CD8, kMarkModelWord = 0x1E30880;   // the letter helper; the word that holds the cursor mark's model
constexpr int kNameLength = 8;

std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// A text line of the page: the colour call, then the text call (the game's order).
void line(MenuKit& kit, Site colourSite, int colourId, Site textSite, int font, int x, int y, std::uint32_t text) {
  kit.text(textSite, font, x, y, text, kit.colour(colourSite, colourId));
}

}  // namespace

std::uint32_t clockText(MenuKit& kit, std::int32_t milliseconds) {
  const std::int32_t seconds = milliseconds / 1000;
  return u1b::bufferText(kit.context().frame, kFormatClock, {u1b::FormatArg::number(seconds / 0xE10), u1b::FormatArg::number((seconds / 0x3C) % 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(milliseconds % 1000)});
}

// Unlike the other pages this one writes state: the menu's counter (`kCounter`) climbs by 2 a tick here, drawing the line under the cursor (the game's order: the page does it, not the state machine).
void drawNameEntry(MenuKit& kit, std::int32_t laps, std::int32_t place) {
  const career::Record& record = kit.record();
  view::MenuCallFrame& frame = kit.context().frame;
  const std::int32_t cursor = asInt(kit.word(word::kSelH));
  line(kit, 0x27151C, 0xFC, 0x271538, 0x14, 0x10B, 0xA0, exeText(kTextCongratulations));
  line(kit, 0x271548, 0xFB, 0x271560, 0x11, 0x126, 0xBA, exeText(kTextNewRecord));
  line(kit, 0x271588, 0xFB, 0x2715A0, 0x14, 0x13A, 0xCE, u1b::bufferText(frame, kFormatLaps, {u1b::FormatArg::number(laps)}));
  const std::uint32_t format = place == 0 ? kFormatFirst : place == 1 ? kFormatSecond : place == 2 ? kFormatThird : kFormatOther;
  const std::uint32_t placeText = u1b::bufferText(frame, format, {u1b::FormatArg::number(place + 1)});
  kit.text(0x27163C, 0x14, 0x1B4, 0xCE, placeText, place != career::kNoTrialPlace ? kit.colour(0x271618, 0xFA) : 0u);
  line(kit, 0x271654, 0xFB, 0x271674, 0x11, 0xCE, 0x112, exeText(kTextEnterName));
  line(kit, 0x271694, cursor != kNameLength ? 0xFB : 0xF8, 0x2716AC, 0x13, 0x22C, 0x122, exeText(kTextOk));
  race::send(kit, 0x2716C8, race::kSendPacket0 + 4 * 3);
  const std::uint32_t name = runtimeText(frame, entry::viewOf(record.name_short));
  line(kit, 0x2716F0, 0xFB, 0x271708, 0xD, 0x116, 0x122, u1b::bufferText(frame, kFormatName, {u1b::FormatArg::text(name)}));
  race::send(kit, 0x27171C, race::kSendPacket0 + 4 * 1);
  if (cursor == kNameLength) {
    kit.sprite(0x271754, 0xAA, 0x210, 0x120, 0xFFFFFF, 1, kit.colour(0x271734, 0xEB));
    race::send(kit, 0x271768, race::kSendPacket0);
  } else {
    const std::int32_t counter = asInt(kit.word(word::kCounter)) + 2;
    kit.word(word::kCounter) = static_cast<std::uint32_t>(counter);
    race::helper(kit, 0x2717BC, 0x25B960, {static_cast<std::uint32_t>(cursor * 0x14 + 0x116), 0x131, static_cast<std::uint32_t>(cursor * 0x14 + 0x12A), 0x131, static_cast<std::uint32_t>(counter), kit.colour(0x2717A0, 0xF4)});
  }
  arrow(kit, 0x2717E4, 0x53, 0x6D, 0xC, 0, kit.colour(0x2717C8, 0xF3));
  arrow(kit, 0x271804, 0x53, 0x10C, 0xC, 1, kit.colour(0x2717EC, 0xF3));
  // The letter under the cursor, big, in two layers (the shadow, then the letter: `0x258CD8(model, glyph, mode)` with the pose the page writes first: x 83 / 87, y 229 / 233, the scale 2.8), a space draws
  // nothing; then glyph 3 of the model at `0x1E30880` in mode 0xB310 (the mark beside it, at x 82, y 189, the scale 1.2). The pose is not an argument of the call: the helper calls are made as the oracle logs them,
  // and no scene request carries the pose to the layer builder yet (the letters are not drawn: the host does not draw the results).
  const std::size_t shown = static_cast<std::size_t>(std::min(cursor, kNameLength - 1));
  const std::int32_t glyph = static_cast<std::int8_t>(record.name_short[shown]) - 0x21;
  const std::uint32_t letters = kit.state().outside[outside_word::kRaceLetters];
  if (glyph >= 0) {
    race::helper(kit, 0x271888, kHelperLetter, {letters, static_cast<std::uint32_t>(glyph), 0xA300});
    race::helper(kit, 0x2718CC, kHelperLetter, {letters, static_cast<std::uint32_t>(glyph), 0xA500});
  }
  race::helper(kit, 0x27191C, kHelperLetter, {kit.word(blockIndex(kMarkModelWord)), 3, 0xB310});
}

void drawTable(MenuKit& kit) {
  const career::Record& record = kit.record();
  view::MenuCallFrame& frame = kit.context().frame;
  line(kit, 0x271944, 0xF8, 0x271964, 0x11, 0xC2, 0x96, exeText(kTextTableTitle));
  for (int i = 0; i < career::kTrialPlaces; ++i) {
    const std::size_t at = static_cast<std::size_t>(i);
    const int y = i * 0x10 + 0xB1;
    line(kit, 0x2719A0, 0xFB, 0x2719BC, 0x12, 0xB6, y, u1b::bufferText(frame, kFormatPlace, {u1b::FormatArg::number(i + 1)}));
    const std::uint32_t name = runtimeText(frame, entry::viewOf(record.trial_rank[at].name));
    const int width = kit.textWidth(0x2719D4, 0x12, name);
    line(kit, 0x2719F0, 0xFB, 0x271A08, 0x12, 0x118 - width / 2, y, name);
    line(kit, 0x271A28, 0xFB, 0x271A40, 0x12, 0x168, y, u1b::bufferText(frame, kFormatTableLaps, {u1b::FormatArg::number(asInt(record.trial_rank[at].value))}));
    const std::int32_t time = asInt(record.trial_rank_ext[at].time);
    line(kit, 0x271A9C, 0xFB, 0x271AB4, 0x12, 0x1A6, y, clockText(kit, time));
    const std::int32_t distance = asInt(record.trial_rank_ext[at].distance);
    const std::int32_t speed = core::softFloatToInt32(core::consoleQuotient(static_cast<float>(distance), static_cast<float>(time)) * kit.exeReal(kRatioToSpeed));
    line(kit, 0x271B04, 0xFB, 0x271B1C, 0x12, 0x21F, y, u1b::bufferText(frame, kFormatSpeed, {u1b::FormatArg::number(speed)}));
  }
}

}  // namespace kamata::ui::menu::trial99_table
