// The pieces the player pages share (vs_player_area.h): the car's heading `0x2B15D0` / `0x2B15F0`, its bars `0x2B1790`, and the one-character texts the pages write into the game's shared buffer
// (docs/behaviour/menus/vs_state_05.md section 3).
#include <array>
#include <string>

#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/ext/vs_player_area.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

// ---- Sites (the jal's address plus 8) -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x2B15F0 (0x2B15D0 is a jump into it: its calls are 0x2B15F0's).
constexpr FadeSites kHeadingFade{0x2B1664, 0x2B1680, 0x2B16A0};
constexpr Site kHeadingColour = 0x2B16F8, kHeadingText = 0x2B1710, kHeadingRestore = 0x2B171C, kLineGauge = 0x2B1730, kLineColourA = 0x2B1744, kLineColourB = 0x2B1750, kLine = 0x2B1774;
// 0x2B1790.
constexpr Site kBarsColour = 0x2B17BC, kBarsSprite = 0x2B17E0;
constexpr std::array<Site, 3> kBarColour = {0x2B1818, 0x2B1854, 0x2B1890}, kBar = {0x2B1830, 0x2B186C, 0x2B18A8};

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kHeadingFormat = 0x334678;                                     // "%s (%s)"
constexpr std::array<std::uint32_t, 4> kKindNames = {0x32FDA0, 0x334660, 0x334668, 0x334670};   // the kinds' names, by the car's place in its class (the specials the fourth)
constexpr std::uint32_t kRatings = car_table::kSpecTable + car_table::kSpecRatings;     // the car's three ratings (signed bytes), a row of `car_table::kSpecTable` a car
constexpr std::array<int, 3> kBarColourIds = {0x54, 0x55, 0x56};
constexpr std::array<int, 3> kBarY = {0x133, 0x13F, 0x14B};
constexpr int kBarX = 0x70, kBarHeight = 6, kBarUnit = 10;
constexpr int kItems = 0x36, kTop = 0x24;

}  // namespace

std::uint32_t immediateCharacter(MenuKit& kit, std::uint32_t instruction) {
  return runtimeText(kit.context().frame, std::string(1, static_cast<char>(kit.exeHalf(instruction) & 0xFFu)));
}

std::uint32_t digitText(MenuKit& kit, std::int32_t digit) { return runtimeText(kit.context().frame, std::string(1, static_cast<char>('0' + digit))); }

void drawCarHeading(MenuKit& kit, const Pool& pool, std::int32_t car) {
  checkedCarRow(car);
  const int ticks = counter(pool);
  const std::uint32_t kind = classCar(car) ? static_cast<std::uint32_t>(car % 3) : 3u;
  fadeIn(kit, kHeadingFade, 0, 0xF8, ticks - kItems);
  const std::uint32_t name = car_table::nameText(car_table::modelOf(kit, static_cast<std::uint32_t>(car)));
  const std::uint32_t heading = u1b::bufferText(kit.context().frame, kHeadingFormat, {u1b::FormatArg::text(name), u1b::FormatArg::text(exeText(kKindNames[kind]))});
  kit.text(kHeadingText, 2, 0x19, 0x46, heading, kit.colour(kHeadingColour, 0xF8));
  kit.colourRestore(kHeadingRestore, 0, 0xF8);
  const int x = truncated(kit.gauge(kLineGauge, ticks - kTop, 0x12, 0x280));
  const std::uint32_t a = kit.colour(kLineColourA, 0xF3), b = kit.colour(kLineColourB, 0xF3);
  gradientLine(kit, kLine, 0, 0x59, x, 0x59, a, b, 0xFFFFFF);
}

void drawCarBars(MenuKit& kit, std::int32_t car, std::uint32_t frame) {
  checkedCarRow(car);
  kit.sprite(kBarsSprite, 0x1D, -8, 9, 0xFFFFFF, 1, kit.colour(kBarsColour, 0xFB));
  for (std::size_t i = 0; i < kBar.size(); ++i) {
    const auto rating = static_cast<std::int8_t>(kit.exeByte(kRatings + car_table::kSpecRowBytes * static_cast<std::uint32_t>(car) + static_cast<std::uint32_t>(i)));
    kit.fill(kBar[i], frame, kBarX, kBarY[i], rating * kBarUnit, kBarHeight, kit.colour(kBarColour[i], kBarColourIds[i]), 0xFFFFFF, 1);
  }
}

}  // namespace kamata::ui::menu::kit::ext::vs
