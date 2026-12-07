#pragma once
// The car scene's load `0x28BED8`: the two resource entries of the scene a screen with a turntable car shows (0x2E8, then 0x2F4), one step a call. Used by the garage's car states and the factory's car page.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

// The car scene's first resource entry (the cars' common scene: the garage, the car select, the factory and the VS car page load it, `0x274120(0x2E8, .., 2)`) and its second.
inline constexpr int kCarSceneEntry = 0x2E8, kCarSceneSecondEntry = 0x2F4;

// One step of the load; 1 when both entries are in. `step` is the game's word 0x3342B4 (gp - 0x63BC): 0 loading the first entry, 1 the second. The caller keeps the word (in its pool) and passes it every call.
int carSceneLoad(MenuKit& kit, std::uint32_t& step);

}  // namespace kamata::ui::menu
