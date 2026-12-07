#include "ui/menu/screens/music_room/music_room_draw.h"

#include <algorithm>

namespace kamata::ui::menu::music_room {

namespace {

using Kind = RoomText::Kind;

constexpr std::uint32_t kModeHelper = 0x258298, kBoxHelper = 0x252CC0, kHelpArrowHelper = 0x2A5450, kSignHelper = 0x25B868, kSwitchHelper = 0x2583A0;
constexpr std::int32_t kPanelFont = 0xD, kHelpFont = 0x11;
constexpr std::int32_t kScreenWidth = 0x280;
constexpr std::int32_t kFadeFull = 0x3C;                                    // the panel's fade at its end (`panelFade`)
constexpr std::int32_t kShadowColour = 0xEB, kTextColour = 0xF6, kArrowColour = 0xF3, kBarColour = 0x89;
constexpr std::uint32_t kFadeColourSite = 0x2A4DD4;                         // 0x2A4DB8's own call of 0x258048
// The panel's texts (the executable's) and the name table (`0x2A5E58`: 20 rows of 0xF8 bytes, the title at +0, the artist at +0x50, the row's key at the next row's -0x54).
constexpr std::uint32_t kStationText = 0x32F4B8, kNoTrackText = 0x32F4D0, kTitleText = 0x32F4E0, kTrackFormat = 0x32F4A8, kRepeatText = 0x32F4F0, kQuoteFormat = 0x334440;
constexpr std::uint32_t kNameTable = 0x312650, kNameKeys = 0x3126F4, kNameStride = 0xF8, kArtistOffset = 0x50;
constexpr std::int32_t kNameRows = 0x14;
// The track whose artist the game writes on two lines: at 0x2A50F4 to 0x2A516C it copies the executable's two texts onto its stack (13 bytes from 0x32F480, 24 from 0x32F490) in place of the table's artist.
constexpr std::int32_t kSplitArtistTrack = 1;
constexpr std::uint32_t kSplitArtistFirst = 0x32F480, kSplitArtistSecond = 0x32F490;
// The help (`0x2A5748`): its first line is built from constants; the text up to its ':' (25 characters) sets the other lines' colons under it.
constexpr std::uint32_t kHelpFunction = 0x2A5748, kStartLabel = 0x32F528, kStartLine = 0x32F538, kExitLabel = 0x32F550, kExitLine = 0x32F560;
constexpr std::uint8_t kHelpColon = 25;
constexpr std::int32_t kHelpSteps = 0xF;   // the help's alpha steps (`helpAlpha` 0 to 0xF)
// The boxes' colours (0x312670: six rows of red, green, blue, alpha), the tiles' (0x3126D0), the dim's rectangle (0x3126E0).
constexpr std::uint32_t kBoxColours = 0x312670, kTileColour = 0x3126D0, kDimRect = 0x3126E0;
constexpr std::int32_t kBoxCount = 6, kFirstBox = 0x118, kFirstTile = 0x11E;

std::int32_t asInt(std::uint32_t word) { return static_cast<std::int32_t>(word); }
std::uint32_t alphaWord(std::int32_t alpha) { return static_cast<std::uint32_t>(alpha) << 24; }

// 0x2A4DB8(id, 0x80, fading): the entry with the panel's fade as its alpha while the fade runs.
std::uint32_t fadedColour(const MusicRoom& room, MusicRoomPainter& painter, std::int32_t id) {
  const std::uint32_t colour = painter.colour(kFadeColourSite, id);
  if (room.fading == 0) return colour;
  return (colour & 0xFFFFFF) + alphaWord(0x80 * room.panelFade / kFadeFull);
}

// 0x2A4F80(text, x, y): a panel line in font 0xD (the wrapper's call is a tail call: its site is the caller's).
void panelText(const MusicRoom& room, MusicRoomPainter& painter, std::uint32_t site, const RoomText& text, std::int32_t x, std::int32_t y) {
  const std::uint32_t shadow = fadedColour(room, painter, kShadowColour);
  const std::uint32_t colour = fadedColour(room, painter, kTextColour);
  painter.textShadow(site, kPanelFont, x, y, text, shadow, colour);
}

// A centred panel line: its width (`0x250788` at `widthSite`), then the line at (0x280 - width) / 2.
void centredText(const MusicRoom& room, MusicRoomPainter& painter, std::uint32_t widthSite, std::uint32_t site, const RoomText& text, std::int32_t y) {
  const std::int32_t width = painter.textWidth(widthSite, kPanelFont, text);
  panelText(room, painter, site, text, (kScreenWidth - width) >> 1, y);
}

// 0x2A5E58: the name table's row of a track key (1 + the row), -1 for none; 0x2A5F18 / 0x2A5F40: its title or artist (0 past the table).
std::int32_t nameRow(MusicRoomPainter& painter, std::int32_t key) {
  for (std::int32_t row = 0; row < kNameRows; ++row)
    if (asInt(painter.exeWord(kNameKeys + static_cast<std::uint32_t>(row) * kNameStride)) == key) return row + 1;
  return -1;
}
std::uint32_t nameText(std::int32_t row, std::uint32_t offset) {
  if (row > kNameRows) return 0;
  return static_cast<std::uint32_t>(static_cast<std::int32_t>(kNameTable + offset) + row * static_cast<std::int32_t>(kNameStride));
}

void noTrackLines(const MusicRoom& room, MusicRoomPainter& painter) {
  centredText(room, painter, 0x2A524C, 0x2A5260, {.kind = Kind::Copy, .address = kStationText}, 0x170);
  panelText(room, painter, 0x2A5280, {.kind = Kind::Copy, .address = kNoTrackText}, 0x66, 0x150);
  centredText(room, painter, 0x2A529C, 0x2A52B0, {.kind = Kind::Copy, .address = kTitleText}, 0x188);
}

void artistLines(const MusicRoom& room, MusicRoomPainter& painter, std::int32_t key) {
  if (room.track != kSplitArtistTrack) {
    centredText(room, painter, 0x2A519C, 0x2A51B4, {.kind = Kind::Copy, .address = nameText(nameRow(painter, key), kArtistOffset)}, 0x170);
    return;
  }
  centredText(room, painter, 0x2A5120, 0x2A5134, {.kind = Kind::Copy, .address = kSplitArtistFirst}, 0x167);
  centredText(room, painter, 0x2A5160, 0x2A5174, {.kind = Kind::Copy, .address = kSplitArtistSecond}, 0x177);
}

void trackLines(const MusicRoom& room, MusicRoomPainter& painter) {
  const std::int32_t key = room.track + 1;
  artistLines(room, painter, key);
  panelText(room, painter, 0x2A51DC, {.kind = Kind::Number, .address = kTrackFormat, .value = static_cast<std::uint32_t>(key)}, 0x66, 0x150);
  const std::uint32_t title = nameText(nameRow(painter, key), 0);
  centredText(room, painter, 0x2A520C, 0x2A5224, {.kind = Kind::Quoted, .address = kQuoteFormat, .value = title}, 0x188);
}

// 0x2A50D0: the station or the track's artist, number and title; the repeat mark; the packet 9.
void drawLines(const MusicRoom& room, MusicRoomPainter& painter) {
  if (room.track < 0) noTrackLines(room, painter);
  else trackLines(room, painter);
  if (room.repeat != 0) {
    const RoomText mark{.kind = Kind::Copy, .address = kRepeatText};
    const std::int32_t width = painter.textWidth(0x2A52D4, kPanelFont, mark);
    const std::uint32_t shadow = fadedColour(room, painter, kShadowColour);
    const std::uint32_t colour = fadedColour(room, painter, kTextColour);
    painter.textShadow(0x2A531C, kPanelFont, 0x236 - width, 0x152, mark, shadow, colour);
  }
  painter.packet(0x2A5324, 9);
}

// 0x2A5338 without its bounce (`stepAfterDrawing`): the left and right arrows and their shadows.
void drawArrows(const MusicRoom& room, MusicRoomPainter& painter) {
  painter.arrow(0x2A5374, 0x4C, 0x176, room.arrow[0] + 0xC, 2, fadedColour(room, painter, kArrowColour));
  painter.arrow(0x2A539C, 0x4E, 0x178, 0xC, 2, fadedColour(room, painter, kTextColour));
  painter.arrow(0x2A53CC, 0x233, 0x176, room.arrow[1] + 0xC, 3, fadedColour(room, painter, kArrowColour));
  painter.arrow(0x2A53F4, 0x235, 0x178, 0xC, 3, fadedColour(room, painter, kTextColour));
}

// 0x2A5000(text, x, y): a help line in font 0x11 with the help's alpha.
void helpText(const MusicRoom& room, MusicRoomPainter& painter, std::uint32_t site, const RoomText& text, std::int32_t x, std::int32_t y) {
  const std::uint32_t shadow = painter.colour(0x2A503C, kShadowColour);
  const std::uint32_t colour = painter.colour(0x2A506C, kTextColour);
  painter.textShadow(site, kHelpFont, x, y, text, (shadow & 0xFFFFFF) + alphaWord((room.helpAlpha << 7) / kHelpSteps), (colour & 0xFFFFFF) | alphaWord(room.helpAlpha * 0x60 / kHelpSteps));
}

void helpArrow(const MusicRoom& room, MusicRoomPainter& painter, std::uint32_t colourSite, std::int32_t id, std::uint32_t site, std::int32_t x, std::int32_t y, std::int32_t direction) {
  const std::uint32_t colour = (painter.colour(colourSite, id) & 0xFFFFFF) | alphaWord((room.helpAlpha << 7) / kHelpSteps);
  painter.helper(site, kHelpArrowHelper, {static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 8, static_cast<std::uint32_t>(direction), colour});
}

// 0x2A5748: the three help lines with their colons in a column, the pad's arrows, the button's sign.
void drawHelp(const MusicRoom& room, MusicRoomPainter& painter) {
  const RoomText select{.kind = Kind::Inline, .address = kHelpFunction, .value = 1};
  const std::int32_t x = (kScreenWidth - painter.textWidth(0x2A57D0, kHelpFont, select)) >> 1;
  helpText(room, painter, 0x2A57F0, select, x, 0x113);
  const std::int32_t colon = x + painter.textWidth(0x2A5814, kHelpFont, {.kind = Kind::Cut, .address = kHelpFunction, .value = 1, .length = kHelpColon, .inner = Kind::Inline});
  helpText(room, painter, 0x2A5844, {.address = kStartLine}, colon - painter.textWidth(0x2A582C, kHelpFont, {.address = kStartLabel}), 0x11F);
  helpText(room, painter, 0x2A5874, {.address = kExitLine}, colon - painter.textWidth(0x2A585C, kHelpFont, {.address = kExitLabel}), 299);
  helpArrow(room, painter, 0x2A5880, kArrowColour, 0x2A58B8, x + 4, 0x118, 2);
  helpArrow(room, painter, 0x2A58C0, kTextColour, 0x2A58FC, x + 6, 0x11A, 2);
  helpArrow(room, painter, 0x2A5904, kArrowColour, 0x2A5940, x + 0xD, 0x118, 3);
  helpArrow(room, painter, 0x2A5948, kTextColour, 0x2A5984, x + 0xF, 0x11A, 3);
  painter.packet(0x2A598C, 10);
  painter.helper(0x2A59A4, kSignHelper, {0xF, 0x106, 0x129, 0x80808080});
  painter.helper(0x2A59B8, kSignHelper, {0xF, 0x108, 299, 0x80000000});
  painter.helper(0x2A59C0, kSwitchHelper, {2});
}

// The six boxes: the first two (the panel's) only with the panel; the alpha follows the fade while it runs, except the panel's when it is still.
void drawBoxes(const MusicRoom& room, MusicRoomPainter& painter) {
  for (std::int32_t i = 0; i < kBoxCount; ++i) {
    if (i < 2 && room.panel == 0) continue;
    const std::uint32_t at = kBoxColours + static_cast<std::uint32_t>(i) * 16;
    const std::uint32_t rgb = painter.exeWord(at) + (painter.exeWord(at + 4) << 8) + (painter.exeWord(at + 8) << 16);
    const std::int32_t alpha = asInt(painter.exeWord(at + 12));
    const std::uint32_t y = i == 5 ? 0xFFFFFFFDu : 0;
    const std::uint32_t row = static_cast<std::uint32_t>(kFirstBox + i);
    if (i >= 2 || room.fading != 0) {
      if (room.panelFade != 0) painter.helper(0x2A5B54, kBoxHelper, {row, 0, y, 0, 0, alphaWord(std::min(room.panelFade * alpha / kFadeFull, 0x80)) + rgb});
    } else {
      painter.helper(0x2A5B94, kBoxHelper, {row, 0, y, 0, 0, alphaWord(alpha) + rgb});
    }
  }
}

// 0x2A4E28: the curtains, every fourth line from the left and the others from the right, as wide as the fade (the gauge, truncated).
void drawCurtains(const MusicRoom& room, MusicRoomPainter& painter) {
  std::int32_t width = kScreenWidth;
  if (room.panelStep > 0) width = static_cast<std::int32_t>(painter.gauge(0x2A4E60, room.panelFade, kFadeFull, kScreenWidth));
  else if (room.panelStep < 0) width = kScreenWidth - static_cast<std::int32_t>(painter.gauge(0x2A4E90, kFadeFull - room.panelFade, kFadeFull, kScreenWidth));
  if (width == 0) return;
  const std::uint32_t colour = alphaWord(room.panelFade * 0x33 / kFadeFull) + 0x408700;
  for (std::int32_t y = 0; y < 0x1C0; y += 4) {
    if ((y & 7) == 0) painter.gradientLine(0x2A4F04, 0, y, width, y, colour, colour, 0xFFFFFF);
    else painter.gradientLine(0x2A4F48, kScreenWidth - width, y, kScreenWidth, y, colour, colour, 0xFFFFFF);
  }
}

// 0x2A4BB0 without its count (`stepAfterDrawing`): 10 by 7 tiles of one of four flickering sprites.
void drawTiles(const MusicRoom& room, MusicRoomPainter& painter) {
  const std::uint32_t rgb = painter.exeWord(kTileColour) + (painter.exeWord(kTileColour + 4) << 8) + (painter.exeWord(kTileColour + 8) << 16);
  const std::uint32_t sprite = static_cast<std::uint32_t>(kFirstTile) + ((room.grid >> 1) & 3);
  for (std::int32_t y = 0; y < 0x181; y += 0x40)
    for (std::int32_t x = 0; x < 0x241; x += 0x40) {
      if (room.fading == 0) painter.helper(0x2A4C9C, kBoxHelper, {sprite, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0, 0, rgb + 0xC000000});
      else painter.helper(0x2A4C50, kBoxHelper, {sprite, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0, 0, alphaWord(room.panelFade / 5) + rgb});
    }
}

void drawBar(const MusicRoom& room, MusicRoomPainter& painter) {
  const std::uint32_t first = fadedColour(room, painter, kBarColour);
  const std::uint32_t second = fadedColour(room, painter, kBarColour);
  painter.gradientLine(0x2A5A6C, 0x3E, 0x165, 0x242, 0x165, first, second, 0xFFFFFF);
}

}  // namespace

void drawMusicRoom(const MusicRoom& room, MusicRoomPainter& painter) {
  if (room.shown == 0) return;
  painter.helper(0x2A5A1C, kModeHelper, {1});
  if (room.panel != 0) {
    drawBar(room, painter);
    drawLines(room, painter);
    if (room.track >= 0) drawArrows(room, painter);
  }
  if (room.helpAlpha != 0) drawHelp(room, painter);
  drawBoxes(room, painter);
  if (room.panelFade != 0) drawCurtains(room, painter);
  drawTiles(room, painter);
  if (room.panelFade != 0) painter.fill(0x2A5C0C, kDimRect, alphaWord(room.panelFade * 0x33 / kFadeFull) | 0x561E00, 0xFFFFFF, 1);
  painter.packet(0x2A5C14, 8);
  painter.helper(0x2A5C1C, kModeHelper, {0});   // a tail call the trace does not log
}

}  // namespace kamata::ui::menu::music_room
