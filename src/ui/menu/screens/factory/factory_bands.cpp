// The tail the factory's colour page and name entries end on (docs/behaviour/menus/factory.md): the code after the machine's switch `0x28FE00` to `0x28FE8C`, which the states 1 and 2 reach by a jump after their own
// copy of the first calls. Sites are the return addresses of the original's calls (jal address plus 8; checked against walks W5b and W5c).
#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu::factory {

namespace {

constexpr Site kBottomColour = 0x28FE68, kBottomFill = 0x28FE80, kBandRestore = 0x28FE8C;
constexpr int kBandColour = 0xF6, kBandAlpha = 0x1E, kTopBandHeight = 0x6C, kBottomBandY = 0x140, kBottomBandHeight = 0x80, kScreenWidth = 0x280;
constexpr std::uint32_t kBandRect = 0x1D6AD00;   // the rectangle block of the tail (the page's own, not the one of the cards)

}  // namespace

void drawBands(MenuKit& kit, const BandSites& sites) {
  kit.colourSave(sites.save, 0, kBandColour);
  kit.colourFade(sites.fade, kBandColour, kBandAlpha);
  kit.fill(sites.topFill, kBandRect, 0, 0, kScreenWidth, kTopBandHeight, kit.colour(sites.topColour, kBandColour), 0xFFFFFF, 1);
  kit.fill(kBottomFill, kBandRect, 0, kBottomBandY, kScreenWidth, kBottomBandHeight, kit.colour(kBottomColour, kBandColour), 0xFFFFFF, 1);
  kit.colourRestore(kBandRestore, 0, kBandColour);
  kit.tiledBackdrop();
}

}  // namespace kamata::ui::menu::factory
