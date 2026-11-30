#include "render/hud/hud_two_player.h"

#include <array>

#include "render/hud/hud_layout_parts.h"

namespace kamata::render::hud {
namespace {

using namespace detail;

// The two-player race's timer panel (`0x217E78(player)`, called by the frame's HUD driver before the player's HUD): the time limit as minutes, a colon and seconds in the time glyphs (the first digit
// blank when it is 0) at the right, with its label and its rows panel. The time limit is the race's (`timeLimit`, frames): the digits are of the limit plus 60 frames (rounded up to the second).
void timerPanel(DrawList& out, const view::HudFacts& hud) {
  constexpr std::int32_t kLabel = 0xF9, kLabelX = 0x1E8, kLabelY = -0x76, kDigitsX = 0x21A, kDigitsY = 0x45, kColon = 10, kRowsX = 0x280, kRowsY = 0x32;
  constexpr std::int32_t kFramesPerSecond = 60, kFramesPerMinute = 3600, kFramesPerTenMinutes = 36000, kRounding = 60;
  std::array<std::int32_t, 5> digit = {0, 0, kColon, 0, 0};
  if (hud.timeLimit > 0) {
    const std::int32_t frames = hud.timeLimit + kRounding;
    digit[0] = (frames / kFramesPerTenMinutes) % 6;
    digit[1] = (frames / kFramesPerMinute) % 10;
    digit[3] = (frames / (kFramesPerSecond * 10)) % 6;
    digit[4] = (frames / kFramesPerSecond) % 10;
    if (digit[0] == 0) digit[0] = -1;
  }
  const std::int32_t y = hud.player * kPlayerRows;
  out.anchor(Anchor::Right);
  sprite(out, kLabel, kLabelX, y + kLabelY, 0, 0, kLabelColour);
  std::int32_t x = 0;
  for (std::int32_t k = 0; k < 5; ++k) {
    if (digit[static_cast<std::size_t>(k)] >= 0) sprite(out, kTimeGlyphs, x + kDigitsX, y + kDigitsY, digit[static_cast<std::size_t>(k)], 0, kTextColour);
    x += k == 2 ? 8 : 0x10;
  }
  out.push_back(draw::Rows{kRowsX, y + kRowsY});
  out.push_back(draw::Upload{draw::Upload::Source::Race});
}

// The two-player race's HUD of one player (`0x2538F0` in race mode 6) and the frame's rules (`0x218060`: four lines across the screen at the rows 0xDF to 0xE2, between the two halves). Everything of
// the player is `player * 0xE0` rows down; the layer takes the half of the screen that is its player's.
void twoPlayerHud(DrawList& out, const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art) {
  constexpr std::int32_t kRuleFirstRow = 0xDF, kRuleRows = 4, kScreenColumns = 0x280, kPlaceShift = -0x1C2, kMapFrameY = 0x72, kMapShadowY = 0x78, kLapY = 0x1C, kLapCells = 0xF1;
  constexpr std::int32_t kSlashX = 0x230, kLapTensX = 0x20A, kLapUnitsX = 0x216, kThresholdTensX = 0x246, kThresholdUnitsX = 0x252, kRacePanel = 0xF5, kRowsX = 0x280, kRowsY = 10;
  const std::int32_t y = hud.player * kPlayerRows;
  out.anchor(Anchor::Stretch);
  for (std::int32_t i = 0; i < kRuleRows; ++i) out.push_back(draw::Stroke{0, kRuleFirstRow + i, kScreenColumns, table(0xF6)});
  timerPanel(out, hud);
  out.anchor(Anchor::Right);
  out.push_back(draw::Pointer{hud.player});
  tachometer(out, hud, art);
  out.anchor(Anchor::Left);   // the course map and its marker, the place and the position box are the left side's (ours, assumed: the original draws them at the screen's left in this layout)
  out.push_back(draw::Map{hud.player, kMapColour, view::kPlayerMarker});
  sprite(out, kPanelFrame, 0, y + kMapFrameY, 0, 0, kTextColour);
  sprite(out, kPanelFrame, 8, y + kMapShadowY, 0, 0, kShadow);
  out.push_back(draw::Upload{draw::Upload::Source::Backdrop});
  placeAndCount(out, hud, carCount, kPlaceShift);
  sprite(out, kPositionLabel, kPlaceShift, y, 0, 0, kHighlightColour);
  out.push_back(draw::Box{hud.player});
  out.anchor(Anchor::Right);   // the lap and the laps, the race panel and its rows
  const std::int32_t lap = hud.lap > hud.lapThreshold ? hud.lapThreshold : hud.lap;
  std::int32_t lapUnits = lap % 10;
  if (lap / 10 == 1) {
    sprite(out, kLapCells, kLapTensX, y + kLapY, 1, 0, kTextColour);
    sprite(out, kLapCells, kLapUnitsX, y + kLapY, 0, 0, kTextColour);
  } else {
    if (lap == 0) lapUnits = 1;
    sprite(out, kLapCells, kLapUnitsX, y + kLapY, lapUnits, 0, kTextColour);
  }
  if (hud.lapThreshold / 10 == 1) sprite(out, kLapCells, kThresholdTensX, y + kLapY, 1, 0, kTextColour);
  sprite(out, kLapCells, kThresholdUnitsX, y + kLapY, hud.lapThreshold % 10, 0, kTextColour);
  sprite(out, kRacePanel, 0, y, 0, 0, kLabelColour);
  out.push_back(draw::Upload{draw::Upload::Source::Race});
  out.push_back(draw::Text{assets::kSlashFont, kSlashX, y + kLapY, "/", kTextColour});
  out.push_back(draw::Upload{draw::Upload::Source::RaceTwo});
  out.push_back(draw::Rows{kRowsX, y | kRowsY});
  out.push_back(draw::Upload{draw::Upload::Source::Race});
}

}  // namespace

void layoutTwoPlayerHud(DrawList& out, const view::HudFacts& hud, std::int32_t carCount, const LayoutArt& art) { twoPlayerHud(out, hud, carCount, art); }

}  // namespace kamata::render::hud
