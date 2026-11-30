#include "ui/menu/kit/ext/runner_draw.h"

#include "ui/menu/kit/ext/draw_primitives.h"

namespace kamata::ui::menu::kit::ext::runner {

namespace {

using view::MenuPrimitive;

// Inner call sites of `0x276A18`.
constexpr Site kFadedSave = 0x276A58, kFadedFade = 0x276A64, kFadedColour = 0x276A74, kFadedText = 0x276A8C;
// Inner call sites of `0x276968` (the picture sprite with a faded colour entry).
constexpr Site kSpriteFadedSave = 0x2769B8, kSpriteFadedFade = 0x2769C4, kSpriteFadedColour = 0x2769CC, kSpriteFadedSprite = 0x2769E8;
// `0x262298`.
constexpr Site kBackGaugeBand = 0x2622F8, kBackBandFill = 0x262320, kBackSave = 0x26232C, kBackGaugeFade = 0x26233C, kBackFade = 0x262354, kBackColourA = 0x262360, kBackColourB = 0x26236C;
constexpr Site kBackLine = 0x262390, kBackRestore = 0x2623A8, kBackGaugePicture = 0x2623C0, kBackPicture = 0x2623FC, kBackWashSave = 0x262428, kBackWashGauge = 0x26243C, kBackWashFade = 0x262454;
constexpr Site kBackWashColour = 0x26245C, kBackWashFill = 0x262474, kBackWashRestore = 0x262480, kBackGaugeTiles = 0x262490, kBackTile = 0x262518;
// `0x262190` and `0x261FD0`.
constexpr Site kBoxColourA = 0x2621FC, kBoxFillA = 0x262214, kBoxColourB = 0x26222C, kBoxFillB = 0x262244, kBoxPacketColour = 0x262034, kBoxPacket = 0x261FD0;
constexpr std::uint32_t kFillRect = 0x1D6AC40;   // the rectangle block the class screen writes before each fill
constexpr std::uint32_t kPacketBox = 0x261FD0;

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

}  // namespace

void textFaded(MenuKit& kit, Site site, int font, int x, int y, int colourId, int alpha, std::uint32_t textRef) {
  kit.append(MenuPrimitive::TextFaded, site, {asWord(font), asWord(x), asWord(y), asWord(colourId), asWord(alpha)});
  kit.colourSave(kFadedSave, 0, colourId);
  kit.colourFade(kFadedFade, colourId, static_cast<std::int8_t>(alpha));
  const std::uint32_t colour = kit.colour(kFadedColour, colourId);
  kit.text(kFadedText, font, x, y, textRef, colour);
  kit.colourRestore(site, 0, colourId);
}

void spriteFaded(MenuKit& kit, Site site, int id, int x, int y, std::uint32_t depth, int flag, int colourId, int alpha) {
  kit.colourSave(kSpriteFadedSave, 0, colourId);
  kit.colourFade(kSpriteFadedFade, colourId, static_cast<std::int8_t>(alpha));
  const std::uint32_t colour = kit.colour(kSpriteFadedColour, colourId);
  kit.sprite(kSpriteFadedSprite, id, x, y, depth, flag, colour);
  kit.colourRestore(site, 0, colourId);
}

void colourDarken(MenuKit& kit, int id, int amount) {
  if (amount == 0 || id < 0 || static_cast<std::size_t>(id) >= kColourEntries) return;   // an id beyond the table reaches memory no colour reads
  std::uint32_t& entry = kit.state().kit.colours[static_cast<std::size_t>(id)];
  const int red = static_cast<int>(entry & 0xFF);
  const int a = amount & 0xFF;
  if (red < a) {
    entry &= 0xFF000000u;
    return;
  }
  if (red - a < 0x100) {
    const std::uint32_t r = static_cast<std::uint32_t>(red - a) & 0xFFu;
    const std::uint32_t g = (((entry >> 8) & 0xFFu) - static_cast<std::uint32_t>(a)) & 0xFFu;
    const std::uint32_t b = (((entry >> 16) & 0xFFu) - static_cast<std::uint32_t>(a)) & 0xFFu;
    entry = (entry & 0xFF000000u) | r | (g << 8) | (b << 16);
  }
}

void classBackdrop(MenuKit& kit, int picture, int frame) {
  // The band across the top (a fill of the top 0x56 rows), then the scan lines every fourth row in the faded entry 0x80.
  const int bandAlpha = static_cast<int>(96.0f - kit.gauge(kBackGaugeBand, frame, 0x3C, 0x60));
  kit.fill(kBackBandFill, kFillRect, 0, 0, 0x280, 0x56, asWord(bandAlpha) << 24, 0xFFFFFF, 1);
  kit.colourSave(kBackSave, 0, 0x80);
  const float fadeA = kit.gauge(kBackGaugeFade, frame, 0x3C, 0x7F);
  kit.colourFade(kBackFade, 0x80, static_cast<int>(fadeA));
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t c0 = kit.colour(kBackColourA, 0x80);
    const std::uint32_t c1 = kit.colour(kBackColourB, 0x80);
    gradientLine(kit, kBackLine, 0, y, 0x280, y, c0, c1, 0xFFFFFF);
  }
  kit.colourRestore(kBackRestore, 0, 0x80);
  if (picture > -1) {
    const float f = kit.gauge(kBackGaugePicture, frame, 0x3C, 0x13);
    kit.sprite(kBackPicture, picture + 0x6C, 0, 0x6E, 0xFFFFFF, 1, asWord(static_cast<int>(19.0f - f)) << 24 | 0x808080u);
  }
  // The wash over the whole screen, in the faded entry 0x81.
  kit.colourSave(kBackWashSave, 0, 0x81);
  const float fadeB = kit.gauge(kBackWashGauge, frame, 0x3C, 0x7F);
  kit.colourFade(kBackWashFade, 0x81, static_cast<int>(fadeB));
  const std::uint32_t wash = kit.colour(kBackWashColour, 0x81);
  kit.fill(kBackWashFill, kFillRect, 0, 0, 0x280, 0x1C0, wash, 0xFFFFFF, 1);
  kit.colourRestore(kBackWashRestore, 0, 0x81);
  // Ten columns of eight tiles, the picture's four patterns rotating with half the frame counter.
  const float tileFade = kit.gauge(kBackGaugeTiles, frame, 0x2D, 0x7F);
  const int alpha = static_cast<int>(127.0f - tileFade);
  const int half = static_cast<int>(kit.word(word::kFrame)) / 2;
  const int pattern = half % 4 + 0x74;
  for (int column = 0; column < 10; ++column)
    for (int row = 0; row < 8; ++row) kit.sprite(kBackTile, pattern, column << 6, row << 6, 0xFFFFFF, 1, 0x808080u + (asWord(alpha) << 24));
}

void arrowBoxes(MenuKit& kit) {
  int left = 200, right = 0xCA;
  for (int i = 0; i < 10; ++i) {
    kit.fill(kBoxFillA, kFillRect, left, 0x104, 0x12, 0x10, kit.colour(kBoxColourA, 0xF3), 0xFFFFFF, 1);
    kit.fill(kBoxFillB, kFillRect, right, 0x106, 0x12, 0x10, kit.colour(kBoxColourB, 0xF6), 0xFFFFFF, 1);
    // `0x261FD0`: two corner packets, each in a colour of the table (the first 0xF6, the second 0xF3); not logged beyond the colour fetches.
    kit.colour(kBoxPacketColour, 0xF6);
    kit.colour(kBoxPacketColour, 0xF3);
    kit.directPacket(kBoxPacket, kPacketBox, {asWord(left), asWord(0xEA), asWord(right + 0x10), 0xFA});
    left += 0x18;
    right += 0x18;
  }
}

}  // namespace kamata::ui::menu::kit::ext::runner
