// 0x284EE8, the backdrop of the New Entry pages and the factory's colour page. Moved from screens/new_entry_difficulty (where it first was written) so that the screens sharing it do not depend on each other.
#include "ui/menu/kit/ext/entry_backdrop.h"

#include "ui/menu/kit/ext/draw_primitives.h"

namespace kamata::ui::menu::kit::ext::entry {

namespace {

// Sites (the jal's address plus 8).
constexpr Site kColourA0 = 0x284F10, kColourA1 = 0x284F1C, kLineA = 0x284F40, kColourB0 = 0x284F48, kColourB1 = 0x284F54, kLineB = 0x284F78;
constexpr Site kColourC0 = 0x284F80, kColourC1 = 0x284F8C, kLineC = 0x284FB0, kColourBand = 0x284FEC, kBand = 0x285004;
constexpr Site kSprite[4] = {0x285060, 0x2850B0, 0x285100, 0x285150};

constexpr std::uint32_t kBandRect = 0x1D6ACC8;     // the rectangle block the game builds its fills in
constexpr std::uint32_t kDimTint = 0x80808080;
constexpr int kRowY[4] = {0x6C, 0xA1, 0xD6, 0x10B};

}  // namespace

void backdrop(MenuKit& kit) {
  std::uint32_t a = kit.colour(kColourA0, 0xF3);
  std::uint32_t b = kit.colour(kColourA1, 0xF3);
  gradientLine(kit, kLineA, 0, 0x6A, 0x280, 0x6A, a, b, 0xFFFFFF);
  a = kit.colour(kColourB0, 0xF3);
  b = kit.colour(kColourB1, 0xF3);
  gradientLine(kit, kLineB, 0, 0x140, 0x280, 0x140, a, b, 0xFFFFFF);
  for (int y = 0x6C; y < 0x140; y += 4) {
    a = kit.colour(kColourC0, 0x80);
    b = kit.colour(kColourC1, 0x80);
    gradientLine(kit, kLineC, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  const std::uint32_t band = kit.colour(kColourBand, 0x81);
  kit.fill(kBand, kBandRect, 0, 0x6C, 0x280, 0xD4, band, 0xFFFFFF, 1);
  const int frame = static_cast<std::int32_t>(kit.word(word::kFrame));
  for (int column = 0; column < 10; ++column) {
    for (int row = 0; row < 4; ++row) {
      const int phase = (frame + row * 2) / 2;
      kit.sprite(kSprite[row], 0x70 + (phase & 3), column << 6, kRowY[row], 0xFFFFFF, 1, kDimTint);
    }
  }
}

}  // namespace kamata::ui::menu::kit::ext::entry
