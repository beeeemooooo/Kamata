#include "render/hud/hud_layout.h"
#include "core/race_mode.h"
#include "render/hud/hud_countdown.h"
#include "render/hud/hud_layout_parts.h"
#include "render/hud/hud_two_player.h"

#include <array>
#include <cstdio>
#include <string>

#include "assets/hud/hud_font.h"
#include "assets/hud/hud_files.h"
#include "render/hud/hud_signs.h"

namespace kamata::render::hud {
namespace {
using namespace detail;

// The colour-table indices and immediates the original names in `0x2538F0` and `0x2524E0` (the table's words are the original's, built at run time; hud.md 7).
constexpr ColourRef kMapMenuColour = table(0xD0);

// Sprites the player's HUD names (the original's indices into its sprite table; the names of the labels are [assumed] from what is drawn next to them, until the art is seen).
constexpr std::int32_t kPlaceDigits = 0xEE, kCountDigits = 0xF0, kSectionLabel = 0xF3, kLapTimeLabel = 0xF4;   // (the sprites and colours the two-player layout shares are in hud_layout_parts.h)
constexpr std::int32_t kLapRecordLabel = 0xF6, kTotalTimeLabel = 0xF8, kCountdownLabel = 0xF9, kCountdownMark = 0xFE;

constexpr std::int32_t kGlyphBlank = 0x14, kGlyphDash = 0xC, kGlyphColon = 0xD, kGlyphMinute = 0xA, kGlyphSecond = 0xB;   // columns of the glyph strip
constexpr std::int32_t kHoursMilliseconds = 3600000, kTensOfMinutesMilliseconds = 600000;

// The glyph offsets of a time row: the second, of the total-time row, differs from the others in the first three.
constexpr std::array<std::int32_t, 11> kGlyphX = {-0x24, -0x14, -4, 10, 0x1A, 0x1F, 0x2F, 0x3E, 0x49, 0x59, 0x69};
constexpr std::array<std::int32_t, 11> kTotalRowGlyphX = {-0x20, -0x10, -6, 10, 0x1A, 0x1F, 0x2F, 0x3E, 0x49, 0x59, 0x69};

// The screen position of a time row of the record (written by the HUD loader, `0x251710` stage 4): rows 0 to 2 at x 0x28, the lap rows at x 0x1FA.
struct RowPosition {
  std::int32_t x, y;
};
constexpr RowPosition rowPosition(std::int32_t row) {
  constexpr std::array<RowPosition, 3> head = {{{0x28, 0x72}, {0x28, 0x96}, {0x28, 0xBA}}};
  return row < 3 ? head[static_cast<std::size_t>(row)] : RowPosition{0x1FA, 100 + 0x14 * (row - 3)};
}

}  // namespace

namespace detail {

void sprite(DrawList& out, std::int32_t index, std::int32_t x, std::int32_t y, std::int32_t column, std::int32_t row, ColourRef colour) {
  out.push_back(draw::Sprite{index, x, y, column, row, colour});
}

// The two-player race's tachometer (kind 0x1B, `0x2524E0`): after the face, the rev light, a bar that is the table's colour 0xEB below the car's red zone and the lit or unlit red above it, and the revs as five
// plain digits (sprite 0xE0, 12 across each, from the units leftwards). The red zone is the executable's table at `0x32B6B8` by the car's class and variant (`LayoutArt::revBands`).
static void revReadout(DrawList& out, const view::HudFacts& hud, const LayoutArt& art, std::int32_t y) {
  constexpr std::int32_t kRevLight = 0xD9, kRevDigits = 0xE0, kDigitStep = 12, kDigitCount = 5, kClassesWithVariants = 6, kVariantsPerClass = 3, kLitRed = 0x77, kUnlitRed = 0x76;
  const std::int32_t index = hud.carClass < kClassesWithVariants ? hud.carClass * kVariantsPerClass + hud.carVariant : hud.carClass + 12;
  const std::int32_t redZone = index >= 0 && static_cast<std::size_t>(index) < art.revBands.size() ? art.revBands[static_cast<std::size_t>(index)] : 0;
  sprite(out, kRevLight, 0, y, 0, 0, hud.revs < redZone ? kTextColour : table(hud.lit ? kLitRed : kUnlitRed));
  std::int32_t revs = hud.revs;
  for (std::int32_t n = 0; n < kDigitCount; ++n) {
    sprite(out, kRevDigits, -n * kDigitStep, y, (revs % 10) % 5, (revs % 10) / 5, kWhite);
    revs /= 10;
  }
}

constexpr std::int32_t kRevDigitsKind = assets::kRevDigitsHudKind, kReelKind = assets::kGearReelHudKind;   // the two kinds `0x2524E0` draws differently (assets/hud/hud_files.h)

// The panel files' packets the lit car's HUD sends (`0x21F980`): the second file only for a lit car, then the first (the order `composeHudSheets` plays them in).
void panelUploads(DrawList& out, const view::HudFacts& hud) {
  if (hud.lit) out.push_back(draw::Upload{draw::Upload::Source::PanelB});
  out.push_back(draw::Upload{draw::Upload::Source::PanelA});
}

// The revs of the kind with the tachometer sweep that shows them in digits (`0x2524E0`, kind 0x13): the digits of the revs from the units leftwards, sprite `kind * 8 + 6` (the speed digits' sprite),
// each 12 across from the first at x = 0x22 and the fourth a thousands separator's width further (0x2F from the first), 0x2E rows above the player's row; none for revs of zero or less.
static void sweepRevDigits(DrawList& out, const view::HudFacts& hud, std::int32_t y) {
  constexpr std::int32_t kFirstX = 0x22, kStep = 0xC, kSeparatedFrom = 0x24, kSeparatedOffset = 0x2F, kRowsAbove = 0x2E;
  std::int32_t revs = hud.revs, offset = 0;
  while (revs > 0) {
    const std::int32_t digit = revs % 10;
    sprite(out, hud.kind * 8 + 6, kFirstX - offset, y - kRowsAbove, digit % 5, digit / 5, kWhite);
    revs /= 10;
    offset = offset == kSeparatedFrom ? kSeparatedOffset : offset + kStep;
  }
}

// 0x2524E0 for the kinds that draw plain digits: the face, the AT or MT mark, the gear, the three speed digits, the lit panel packets. The player's elements are `player * 0xE0` rows down (the
// two-player race); the sprite `kind | 1` is drawn at row 0 for every player (the original's literal). Two kinds differ (docs/formats/HUD.md 7): kind 0x13 draws its revs in digits, its speed digits are
// 0xD apart with the units always shown and the hundreds blank, and it skips the sprite `kind | 1`; kind 0x14 shows the hundreds and tens always (as 0, 1 and 2 do) and its gear sprite is a reel,
// the column `gear + 1` at `(gear + 1) * 0xD` rows above the row.
void tachometer(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  constexpr std::int32_t kReelStep = 0xD, kNarrowDigitStep = 0xD;
  const std::int32_t base = hud.kind * 8, width = hud.kind == kRevDigitsKind ? kNarrowDigitStep : art.speedDigitWidth, y = hud.player * kPlayerRows;
  sprite(out, base | 2, 0, y, 0, 0, kWhite);
  if (hud.kind == assets::kTwoPlayerHudKind) revReadout(out, hud, art, y);
  if (hud.kind == kRevDigitsKind) sweepRevDigits(out, hud, y);
  sprite(out, base + hud.manual + 3, 0, y, 0, 0, kWhite);
  if (hud.kind == kReelKind) sprite(out, base + 5, 0, y - (hud.gear + 1) * kReelStep, hud.gear + 1, 0, kWhite);
  else sprite(out, base + 5, 0, y, hud.gear, 0, kWhite);
  const std::int32_t speed = static_cast<std::int32_t>(static_cast<std::uint32_t>(hud.shownSpeed) * 0x3Eu);   // wraps as the original's 32-bit multiply
  const std::int32_t hundreds = speed / 10000, tens = (speed / 1000) % 10, units = (speed / 100) % 10;
  const std::int32_t digit = speedDigitSprite(hud.kind);
  const bool alwaysShown = hud.kind == 0 || hud.kind == 1 || hud.kind == 2 || hud.kind == kReelKind;   // these kinds show a zero in front, the others blank it
  if (hundreds != 0 || alwaysShown) sprite(out, digit, 0, y, hundreds % 5, hundreds / 5, kWhite);
  if (hundreds != 0 || tens != 0 || alwaysShown) sprite(out, digit, width, y, tens % 5, tens / 5, kWhite);
  sprite(out, digit, width << 1, y, units % 5, units / 5, kWhite);
  sprite(out, base + 7, 0, y, 0, 0, kWhite);
  if (hud.kind != kRevDigitsKind) sprite(out, base | 1, 0, 0, 0, 0, kWhite);
  sprite(out, base, 0, y, 0, 0, kDimmed);
  panelUploads(out, hud);
}

// Kind 0x13 only (`0x2538F0` at 0x2539AC): before the pointer's own call it draws the sprite `kind | 1` at the origin, the lit panel packets and resets the blend and the alpha test to the HUD's
// own (the standard blend, the greater-than-0x40 test: the state the layer is already in, so those two calls carry nothing here).
void beforeTheRevDigitsPointer(DrawList& out, const view::HudFacts& hud) {
  sprite(out, hud.kind * 8 | 1, 0, 0, 0, 0, kWhite);
  panelUploads(out, hud);
}

// The place and the car count (or, in the section race, the lap and a 3), each drawn twice: the second pass is the shadow.
void placeAndCount(DrawList& out, const view::HudFacts& hud, std::int32_t carCount, std::int32_t xBase) {
  std::int32_t placeTens = 0, placeUnits = 0, countTens = 0, countUnits = 0;
  if (hud.raceMode == core::RaceMode::TimeAttack) {   // the section race shows the lap (1 to 3) of the section in place of the place, and no car count digits but a 3
    placeUnits = hud.lap < 4 ? (hud.lap < 1 ? 1 : hud.lap) : 3;
    countUnits = 3;
  } else {
    placeTens = hud.place / 10;
    placeUnits = hud.place % 10;
    countTens = carCount / 10;
    countUnits = carCount % 10;
  }
  for (std::int32_t pass = 0; pass < 2; ++pass) {
    const ColourRef colour = pass == 0 ? kTextColour : kShadow;
    const std::int32_t dx = xBase + pass * 6, dy = hud.player * kPlayerRows + pass * 6;
    sprite(out, kCountDigits, dx + 0x22B, dy + 0x3A, 10, 0, colour);
    if (placeTens == 0) {
      sprite(out, kPlaceDigits, dx + 0x1E6, dy + 0x18, placeUnits % 5, placeUnits / 5, colour);
    } else {
      sprite(out, kPlaceDigits, dx + (placeUnits == 1 ? 0x1C2 : 0x1B8), dy + 0x18, placeTens, 0, colour);
      sprite(out, kPlaceDigits, dx + 0x1EB, dy + 0x18, placeUnits % 5, placeUnits / 5, colour);
    }
    if (countTens == 0) {
      sprite(out, kCountDigits, dx + 0x242, dy + 0x3A, countUnits, 0, colour);
    } else {
      sprite(out, kCountDigits, dx + 0x237, dy + 0x3A, countTens, 0, colour);
      if (countUnits == 1) sprite(out, kCountDigits, dx + 0x242, dy + 0x3A, 1, 0, colour);
      else sprite(out, kCountDigits, dx + 0x245, dy + 0x3A, countUnits, 0, colour);
    }
  }
}

}  // namespace detail

namespace {

// The slot of a row of the record: 0 the best lap, 1 the total, 2 the countdown, 3 and up the lap rows.
std::int32_t slotValue(const view::HudFacts& hud, std::int32_t row) {
  if (row == 0) return hud.bestLap;
  if (row == 1) return hud.total;
  if (row == 2) return hud.countdown;
  return hud.lapRows[static_cast<std::size_t>(row - 3)];
}

// The eleven glyph columns of a time row: [tens of minutes or blank, minutes, mark, ..] as the original builds them (a time under 1 ms is dashes).
struct TimeRow {
  std::array<std::int32_t, 11> glyph{};
  bool highlight = false;
};

TimeRow timeRow(const view::HudFacts& hud, std::int32_t row) {
  TimeRow out;
  auto& g = out.glyph;
  if (hud.raceMode == core::RaceMode::NinetyNineTrial && row == 1) {
    if (hud.total < 1) {
      g[0] = kGlyphDash;
      g[1] = kGlyphColon;
      g[2] = kGlyphDash;
    } else {
      g[0] = hud.total / kHoursMilliseconds;
      g[1] = kGlyphColon;
      g[2] = (hud.total / kTensOfMinutesMilliseconds) % 6;
    }
  } else if (row < 3) {
    g[0] = g[1] = g[2] = kGlyphBlank;
  } else {
    const std::int32_t rows = hud.lapRowCount;
    std::int32_t lap = hud.lap == 0 ? 1 : hud.lap;
    if (lap < rows) lap = rows;
    if (hud.lapThreshold <= lap) lap = hud.lapThreshold;
    if (hud.lapThreshold < 6) lap = rows;
    const std::int32_t label = (lap - rows) - 2 + row;
    const std::int32_t tens = label / 10;
    g[1] = label % 10;
    g[0] = tens != 0 ? tens : kGlyphBlank;
    g[2] = kGlyphColon;
  }
  const std::int32_t time = slotValue(hud, row);
  if (time < 1) {
    g[3] = g[5] = g[6] = g[8] = g[9] = g[10] = kGlyphDash;
  } else {
    if (row > 2) out.highlight = time == hud.bestLap;
    const std::int32_t ms = time % 1000;
    g[10] = ms % 10;
    g[6] = (time / 1000) % 60;
    g[5] = g[6] / 10;
    g[6] = g[6] % 10;
    g[3] = ((time / 1000) / 60) % 10;
    g[8] = ms / 100;
    g[9] = (ms / 10) % 10;
  }
  g[7] = kGlyphSecond;
  g[4] = kGlyphMinute;
  return out;
}

// The countdown row: two digits of seconds, none while there is no countdown.
void countdownRow(DrawList& out, const view::HudFacts& hud) {
  if (hud.countdown == -1) return;
  const RowPosition at = rowPosition(2);
  const std::int32_t seconds = (hud.countdown / 1000) % 100;
  if (seconds / 10 != 0) sprite(out, kTimeGlyphs, at.x + kGlyphX[5], at.y, seconds / 10, 0, kTextColour);
  sprite(out, kTimeGlyphs, at.x + kGlyphX[6], at.y, seconds % 10, 0, kTextColour);
}

// The rows of times: the best lap, the total, the countdown, then the lap rows.
void timeRows(DrawList& out, const view::HudFacts& hud) {
  const std::int32_t rows = hud.lapRowCount + 3;
  for (std::int32_t row = 0; row < rows; ++row) {
    out.anchor(row < 3 ? Anchor::Left : Anchor::Right);   // the best lap, the total and the countdown are the left panels' rows, the lap rows the right block's
    if (row == 2) {
      countdownRow(out, hud);
      continue;
    }
    const TimeRow built = timeRow(hud, row);
    const RowPosition at = rowPosition(row);
    for (std::size_t k = 0; k < built.glyph.size(); ++k) {
      const ColourRef colour = k < 3 && row > 2 ? kLabelColour : (built.highlight ? kHighlightColour : kTextColour);
      const std::int32_t offset = row == 1 ? kTotalRowGlyphX[k] : kGlyphX[k];
      sprite(out, kTimeGlyphs, at.x + offset, at.y, built.glyph[k], 0, colour);
    }
  }
}

// The duel's course-map markers (`0x2538F0` in race mode 1, after the player's): one rival with the colour table's word 0xD1 + the opponent, or in Battle Royal the four computer cars' with the words
// 0xD1 + 3, 0, 2 and 1 in that order (the game's own small table `{3, 0, 2, 1}`).
void rivalMarkers(DrawList& out, const view::HudFacts& hud) {
  constexpr std::int32_t kFirstRivalWord = 0xD1;
  constexpr std::array<std::int32_t, view::kMaxRivals> kBattleRoyalWords = {3, 0, 2, 1};
  if (hud.rivals == 1) {
    out.push_back(draw::Map{0, table(static_cast<std::uint32_t>(kFirstRivalWord + hud.opponent)), view::kRivalMarker});
    return;
  }
  for (std::int32_t k = 0; k < hud.rivals && k < view::kMaxRivals; ++k) out.push_back(draw::Map{0, table(static_cast<std::uint32_t>(kFirstRivalWord + kBattleRoyalWords[static_cast<std::size_t>(k)])), view::kRivalMarker + k});
}

}  // namespace

core::Outcome<HudLayout> layoutHudAnchored(const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art) {
  using Result = core::Outcome<HudLayout>;
  switch (hud.raceMode) {
    case core::RaceMode::TwoPlayers: {
      if (hud.kind != assets::kTwoPlayerHudKind) return Result::failure("the two-player race has the HUD kind " + std::to_string(assets::kTwoPlayerHudKind) + ", not " + std::to_string(hud.kind));
      if (hud.player < 0 || hud.player > 1) return Result::failure("a two-player HUD of the player " + std::to_string(hud.player));
      DrawList two;
      layoutCountdown(two, hud, art);   // (`0x216900`, before the driver: it ends on top)
      layoutTwoPlayerHud(two, hud, carCount, art);
      return Result::success(HudLayout{two.takeCalls(), two.takeAnchors()});
    }
    case core::RaceMode::Duel:
    case core::RaceMode::GrandPrix:
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun:
    case core::RaceMode::NinetyNineTrial:
    case core::RaceMode::PacMan:
    case core::RaceMode::Demo: break;
  }
  if (hud.kind < 0 || hud.kind > assets::kLargestHudKind) return Result::failure("the one-player HUD of the kind " + std::to_string(hud.kind) + ", outside 0 to " + std::to_string(assets::kLargestHudKind));
  if (hud.lapRowCount < 0 || hud.lapRowCount > view::kHudLapRows) return Result::failure("a lap row count outside 0 to " + std::to_string(view::kHudLapRows));

  DrawList out;
  layoutCountdown(out, hud, art);   // the frame handler draws it before the driver (`0x216900` before `0x218060`), so it ends on top
  layoutMessage(out, hud, art);   // (sets its own anchors: the text centred, the two lines stretched)
  out.anchor(Anchor::Right);   // the tachometer, its needle, the position block and the lap rows are the right side's elements (hud.md 9.12)
  if (hud.kind == kRevDigitsKind) beforeTheRevDigitsPointer(out, hud);
  out.push_back(draw::Pointer{hud.player});
  tachometer(out, hud, art);
  if (hud.raceMode == core::RaceMode::FreeRun) return Result::success(HudLayout{out.takeCalls(), out.takeAnchors()});

  out.anchor(Anchor::Left);   // the course map and its markers, the lap record and total time panels
  out.push_back(draw::Map{0, kMapColour, view::kPlayerMarker});
  if (hud.raceMode == core::RaceMode::GrandPrix || hud.raceMode == core::RaceMode::PacMan) out.push_back(draw::Map{0, kMapMenuColour, view::kLeaderMarker});
  if (hud.raceMode == core::RaceMode::Duel) rivalMarkers(out, hud);
  sprite(out, kPanelFrame, 0, 0, 0, 0, kTextColour);
  sprite(out, kPanelFrame, 8, 6, 0, 0, kShadow);
  out.push_back(draw::Upload{draw::Upload::Source::Backdrop});
  out.anchor(Anchor::Right);
  placeAndCount(out, hud, carCount);
  timeRows(out, hud);   // (its rows 0 to 2 are on the left and set that)
  out.anchor(Anchor::Right);
  sprite(out, hud.raceMode == core::RaceMode::TimeAttack ? kSectionLabel : kPositionLabel, 0, 0, 0, 0, kHighlightColour);
  out.push_back(draw::Box{0});
  sprite(out, kLapTimeLabel, 0, 0, 0, 0, kLabelColour);
  out.push_back(draw::Frame{0x1C6, 0x4E});
  out.anchor(Anchor::Left);
  sprite(out, kLapRecordLabel, 0, 0, 0, 0, kLabelColour);
  out.push_back(draw::Rows{0, 0x60});
  sprite(out, kTotalTimeLabel, 0, 0, 0, 0, kLabelColour);
  out.push_back(draw::Rows{0, 0x84});
  if (hud.countdown != -1) {
    sprite(out, kCountdownLabel, 0, 0, 0, 0, kLabelColour);
    sprite(out, kCountdownMark, 0x78, 0xB8, 0, 0, kTextColour);
    out.push_back(draw::Rows{0, 0xA8});
  }
  out.anchor(Anchor::Right);
  for (std::int32_t row = 0; row < hud.lapRowCount; ++row) out.push_back(draw::Line{0x1D0, 0x61 + 0x14 * row});
  out.push_back(draw::Upload{draw::Upload::Source::Race});
  layoutSigns(out, hud, art);
  return Result::success(HudLayout{out.takeCalls(), out.takeAnchors()});
}

core::Outcome<std::vector<HudDraw>> layoutHud(const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art) {
  auto layout = layoutHudAnchored(hud, carCount, art);
  if (!layout.ok()) return core::Outcome<std::vector<HudDraw>>::failure(layout.error);
  return core::Outcome<std::vector<HudDraw>>::success(std::move(layout.value.draws));
}

}  // namespace kamata::render::hud
