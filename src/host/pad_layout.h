#pragma once
// Which layout a gamepad has (kamata.ini `[controls] pad_layout`, `--pad-layout`; the mapping itself is host/gamepad_mapping.h). Depends on nothing.
#include <optional>
#include <string_view>

namespace kamata::host {

// `Game`: the game's own DualShock layout (the default): Cross and Square the pedals, L2 and R2 (the triggers) the look back, Triangle the view and the menus' cancel, Circle nothing. `Analog` (ours): the triggers' travel the throttle (R2) and
// the brake (L2) as pressures, Cross and Square still the pedals fully pressed, and the look back on Circle alone (playtest 4: docs/status/k8/playtest-4-race.md 3).
enum class PadLayout { Game, Analog };
inline constexpr PadLayout kDefaultPadLayout = PadLayout::Game;

// The layout a setting's or a switch's word names ("game", "analog"), none for any other word.
inline std::optional<PadLayout> padLayoutNamed(std::string_view word) {
  if (word == "game") return PadLayout::Game;
  if (word == "analog") return PadLayout::Analog;
  return std::nullopt;
}

}  // namespace kamata::host
