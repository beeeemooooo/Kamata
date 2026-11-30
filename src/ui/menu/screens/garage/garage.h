#pragma once
// Screen 17, the garage (cars, engines, trophies, medals): the dispatcher's case 0x17, `0x27B138`, and its drawing `0x27C6F0` (docs/behaviour/menus/garage.md). The demo (states 0x14 to 0x1B) runs the kit's
// turntable (`kit/ext/turntable.h`).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepGarage(MenuKit& kit, std::size_t row);

namespace garage {

// The site of the car model loads' poll (`0x274240`, state 6): the host's answer waits for the scene's car set there (K8 G2, host/menu_services.cpp).
inline constexpr Site kCarModelSite = 0x27B7B4;

// The screen's own words, in order: its pool in `MenuState::screen` holds these as the game's words (the test module seeds them from the trace at a row's entry and compares them every tick).
inline constexpr std::array<std::uint32_t, 6> kPoolAddresses = {0x334100, 0x334104, 0x334108, 0x33410C, 0x334BD4, 0x3342B4};
// The demo's rows (K8 U5, W15d) mirror two more: the turntable's load steps (`kit/ext/turntable.h`), which the traces before W15d do not hold.
inline constexpr std::array<std::uint32_t, 8> kDemoPoolAddresses = {0x334100, 0x334104, 0x334108, 0x33410C, 0x334BD4, 0x3342B4, 0x334138, 0x33413C};
enum PoolWord : std::size_t {
  kLoadIndex,   // 0x334100: the entry the load states are at
  kLoadCount,   // 0x334104: how many the last load made (the views' list count)
  kLoadStep,    // 0x334108: the load states' step
  kLoadOwned,   // 0x33410C: cleared when a view leaves
  kEasedX,      // 0x334BD4 (float bits): the camera's x easing toward the selection
  kSceneStep,   // 0x3342B4 (gp - 0x63BC): the step of the car scene's load `0x28BED8`
  kModelStep,   // 0x334138: the turntable's model load `0x27E7F8`
  kPaintStep,   // 0x33413C (gp - 0x6534): the turntable's paint load `0x27E980`
};

}  // namespace garage

}  // namespace kamata::ui::menu
