#pragma once
// The status report's turntable a menus' jump draws with no flow (host/live/turntable_shot.h), and which jump is which phase of the `Turntable` request.
#include <cstdint>
#include <optional>

#include "host/menu_jump.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {

// The turntable's drawing phase a jump shows (`view::turntable_word::kPhaseCar` or `kPhaseEngine`), or nothing for a jump that is not the turntable's.
constexpr std::optional<std::uint32_t> turntablePhaseOf(MenuJump jump) {
  switch (jump) {
    case MenuJump::TurntableCar: return view::turntable_word::kPhaseCar;
    case MenuJump::TurntableEngine: return view::turntable_word::kPhaseEngine;
    case MenuJump::Standings:
    case MenuJump::Duel:
    case MenuJump::DuelFifth:
    case MenuJump::DuelLost:
    case MenuJump::EatIt:
    case MenuJump::Trial99: return std::nullopt;
  }
  return std::nullopt;
}

// The paint the turntable's picture tools and tests give the car (a `CarPaint` request's four colours, red | green << 8 | blue << 16): a blue body and three greys.
inline constexpr std::uint32_t kTurntableShotPaint[4] = {0x2020C0, 0x404040, 0x808080, 0xC0C0C0};

}  // namespace kamata::host
