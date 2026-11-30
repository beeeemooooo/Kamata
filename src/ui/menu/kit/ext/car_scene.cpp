#include "ui/menu/kit/ext/car_scene.h"

namespace kamata::ui::menu::kit::ext::car {

namespace {
// `0x259FB8`'s call sites (the return addresses).
constexpr Site kPulseStateOn = 0x25A004, kPulseFill = 0x25A040, kPulseStateOff = 0x25A064;
constexpr std::uint32_t kFullScreenRect = 0x1D6ABF0;   // the rectangle block the function writes: x 0, y 0, width 0x280, height 0x1C0
constexpr int kScreenWidth = 0x280, kScreenHeight = 0x1C0;
}  // namespace

void sceneFill(MenuKit& kit, Site site, std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t alpha) { kit.directPacket(site, 0x21E968, {r, g, b, alpha}); }

bool pulseFade(MenuKit& kit, std::int32_t& level, std::uint32_t& falling) {
  level += falling == 0 ? 0x20 : -0x10;
  kit.drawState(kPulseStateOn, {1, 6, 0x40, 1, 0, 0, 1, 2});
  kit.fill(kPulseFill, kFullScreenRect, 0, 0, kScreenWidth, kScreenHeight, static_cast<std::uint32_t>(level) << 24, 0xFFFFFF, 1);
  kit.drawState(kPulseStateOff, {0, 0, 0, 0, 0, 0, 0, 0});
  if (level == 0) {
    falling = 0;
    return true;
  }
  if (level == 0x80) falling = 1;
  return false;
}

}  // namespace kamata::ui::menu::kit::ext::car
