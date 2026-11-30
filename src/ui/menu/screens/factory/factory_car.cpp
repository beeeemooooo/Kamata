// The factory's car page: state 6 of the machine `0x28F580` (docs/behaviour/menus/factory.md), the page CAR DESIGN opens once the emblem is unlocked: its load (sub-mode -2 the car scene `0x28BED8`, -1 the
// nine paints, one `0x274240` poll a tick), the fade in (sub-mode 0: the record's bytes from `car_state` kept), the leave (sub-mode 3: the cancel item puts them back), the header `0x28CF20` (the car's name, the
// four colour swatches, the labels and three lines) and, from sub-mode 0 on, the page proper `0x28E148` (factory_car_page.cpp). Sites are the return addresses of the original's calls (jal address plus 8;
// checked against walks W5d and W5e).
#include <optional>

#include "ui/menu/kit/ext/car_scene_load.h"
#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/factory/factory_car_parts.h"

namespace kamata::ui::menu::factory {

namespace {

using kit::ext::u1b::bufferText;
using kit::ext::u1b::FormatArg;

// ---- Sites ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The loading line and the load, in the machine (`0x28F580`).
constexpr Site kPaintsColour = 0x28FFD8, kPaintsText = 0x28FFF0, kPaintLoad = kPaintLoadSite;
constexpr Site kSceneColour = 0x2900B0, kSceneText = 0x2900C8;
// The header `0x28CF20`.
constexpr Site kLetters = 0x28D00C, kNameWidth = 0x28D03C, kNameColour = 0x28D058, kNameText = 0x28D070;
constexpr Site kSwatchColour = 0x28D090, kSwatchBack = 0x28D0B4, kSwatchWell = 0x28D118, kSwatchFill = 0x28D13C;
constexpr Site kColoursColour = 0x28D14C, kColoursText = 0x28D16C, kStyleColour = 0x28D19C, kStyleText = 0x28D1B4, kPageColour = 0x28D1BC, kPageText = 0x28D1D4, kSlotColour = 0x28D1F4, kSlotText = 0x28D20C;
constexpr Site kLineColourA = 0x28D21C, kLineColourB = 0x28D228, kLine = 0x28D24C;
// The page's fade in and leave, in the machine.
constexpr Site kPageFadeIn = 0x2900FC, kPageFadeOut = 0x29020C;

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kStyleNames = 0x32ED78, kPageLabel = 0x32EDA0, kColoursLabel = 0x3342D0;   // the three style names (12 bytes each), two labels
constexpr std::uint32_t kSlotFormat = 0x3342D8;   // the colour set's letter's sprintf format
constexpr std::uint32_t kLettersText = 0x3342C8, kLettersScale = 0x333820;   // the heading in 3D letters
constexpr std::uint32_t kLettersMode = 0xB300;   // the 3D letters' font and layout word of the heading
constexpr std::uint32_t kColourAlpha = 0x80000000u;   // the swatch colour's alpha (0x80 is opaque)
constexpr int kLetterA = 0x41;                       // the colour set's number is drawn as a letter from 'A'
constexpr int kPaints = 9, kHeaderColour = 0xFB, kLineColour = 0xF3;
constexpr std::uint32_t kSubPage = 0, kSubPageChoose = 1, kSubLeave = 3;   // the page's sub-modes: the fade in (the load ends on it), the page, the leave
constexpr std::uint32_t kPreludeBack = 4;                               // the prelude word the main page runs under again
constexpr std::uint32_t kCancelItem = 7, kLeaveItem = 8;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
// The model number of the car the cursor is on (the table's first halfword, `lhu`); a cursor past the list gives 0.
std::uint32_t modelAt(MenuKit& kit, int cursor) {
  const std::optional<std::uint32_t> row = car::cursorRow(kit, cursor);
  return row ? kit::ext::car_table::modelOf(kit, *row) : 0;
}

// 0x28CF20: the header over the page: the heading, the car's name, the four swatches of the colour set, the labels and the three lines.
void drawHeader(MenuKit& kit, std::uint32_t model) {
  const career::Record& record = kit.record();
  letters3d(kit, kLetters, exeText(kLettersText), kLettersMode, 24.0f, 34.0f, kit.exeReal(kLettersScale));
  const std::uint32_t name = bufferText(kit.context().frame, kStringFormat, {FormatArg::text(kit::ext::car_table::nameText(model))});
  const int width = kit.textWidth(kNameWidth, 6, name);
  kit.text(kNameText, 6, 0xD2 - width / 2, 0x11, name, kit.colour(kNameColour, kHeaderColour));
  const auto& set = record.team_colours[static_cast<std::size_t>(record.colour_slot) % record.team_colours.size()];
  int y = 0x116;
  for (const career::Rgb& swatch : set) {
    kit.sprite(kSwatchBack, 0x5B, y, 0xA, 0xFFFFFF, 1, kit.colour(kSwatchColour, kHeaderColour));
    const std::uint32_t colour = asWord((swatch.r >> 1) + (swatch.g >> 1) * 0x100 + (swatch.b >> 1) * 0x10000) + kColourAlpha;
    kit.spriteWidth(kSwatchWell, 0x55, y + 1, 0xD, 0xE, colour);
    kit.sprite(kSwatchFill, 0x59, y + 0xF, 0xD, 0xFFFFFF, 1, colour);
    y += 0x1B;
  }
  kit.text(kColoursText, 5, 0x184, 0xA, exeText(kColoursLabel), kit.colour(kColoursColour, kHeaderColour));
  // The three style names are copied onto the function's stack first (twelve bytes each): the call takes the copy of the record's style.
  const std::uint32_t style = 12 * asWord(record.emblem_index);
  kit.text(kStyleText, 0, 0x196, 0x18, stackSlotText(kStyleNames + style, style), kit.colour(kStyleColour, kHeaderColour));
  kit.text(kPageText, 6, 0x216, 0xA, exeText(kPageLabel), kit.colour(kPageColour, kHeaderColour));
  const std::uint32_t slot = bufferText(kit.context().frame, kSlotFormat, {FormatArg::number(record.colour_slot + kLetterA)});
  kit.text(kSlotText, 0, 0x23C, 0x18, slot, kit.colour(kSlotColour, kHeaderColour));
  for (int line = 0, lineY = 0x27; line < 3; ++line, lineY += 4) {
    const std::uint32_t a = kit.colour(kLineColourA, kLineColour);
    const std::uint32_t b = kit.colour(kLineColourB, kLineColour);
    gradientLine(kit, kLine, 0, lineY, 0x280, lineY, a, b, 0xFFFFFF);
  }
}

}  // namespace

// State 6 of `0x28F580`. Sub-mode -2 loads the car scene, -1 the nine paints of the car under the cursor (the page's index word counts them); the sub-mode 0 the load ends on fades the page in.
MenuResult stepCarPage(MenuKit& kit, std::size_t row) {
  FactoryPool pool = readPool<FactoryPool>(kit.state(), row);
  std::uint32_t& sub = kit.word(word::kSubMode);
  const std::uint32_t model = modelAt(kit, asInt(kit.word(kCarCursor)));
  car::nameCarSet(kit);   // the car the host builds, from the page's loads on (D1946)
  if (sub == kSubLoadingLast) {
    kit::ext::loadingLine(kit, kLoadingLine, kPaintsColour, kPaintsText);
    const int index = asInt(kit.word(kCarLoadIndex));
    const int made = kit.loader(kPaintLoad, LoaderFn::ModelLoad, {asInt(model), index % 3, index / 3, index});   // a3 still holds the index (as the garage's loads)
    if (made == index + 1) {
      kit.word(kCarLoadIndex) = asWord(made);
      if (made == kPaints) sub = kSubPage;
    }
  }
  if (sub == kSubLoading) {
    kit::ext::loadingLine(kit, kLoadingLine, kSceneColour, kSceneText);
    if (carSceneLoad(kit, pool.sceneStep) == 1) sub = kSubLoadingLast;   // (the game also copies the word 0x335004 to 0x335034: the loader's heap mark, not modelled)
  }
  if (sub == kSubPage) {
    const int faded = kit.fadeInStep(kPageFadeIn);
    if (faded == 1) {
      sub = kSubPageChoose;
    } else if (faded == 2) {   // the cursors at 0 and the record's bytes from `car_state` kept for the cancel and UNDO
      kit.word(word::kSelV) = 0;
      kit.word(word::kSelH) = 0;
      car::backupRecord(kit, pool);
    }
  }
  if (sub == kSubLeave && kit.fadeOutStep(kPageFadeOut)) {   // back to the main page; the cancel item puts the record's bytes back
    kit.word(word::kPrelude) = kPreludeBack;
    sub = kSubPage;
    kit.word(word::kState) = kStateMain;
    std::uint32_t& sel = kit.word(word::kSelV);
    if (sel == kCancelItem) {
      car::restoreRecord(kit, pool);
      sel = 0;
    } else if (sel == kLeaveItem) {
      sel = 0;
    }
  }
  drawHeader(kit, model);
  if (asInt(sub) >= 0) car::runPage(kit, pool);
  writePool(kit.state(), row, pool);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::factory
