#pragma once
// The pad's words as the flow hands them to a screen (K8): the record of one port of the game's pad driver by name, plain 16-bit words. The menus read edges and the repeat word, never levels
// (docs/behaviour/menus.md 2), so a screen gets them all. The layers that make and use them are not this one's: `sim` makes them (`sim::PadMenuWords` and the race's `Pad`), `host` copies them here, and
// `ui::menu::MenuPad` is made from them (a field for a field) where a menu screen is stepped. `flow` includes none of the three.
#include <array>
#include <cstdint>

namespace kamata::flow {

struct PadWords {
  std::uint16_t held = 0;        // +0x1C
  std::uint16_t previous = 0;    // +0x1E
  std::uint16_t pressed = 0;     // +0x20: the edge
  std::uint16_t released = 0;    // +0x22
  std::uint16_t repeat = 0;      // +0x24: the edge, or the held word again after 46 unchanged updates and then every 6
  std::uint16_t counter = 0;     // +0x26: the unchanged counter
  std::uint16_t decision = 0;    // +0x44: pressed masked with 0x840
  std::uint16_t cancel = 0;      // +0x46: pressed masked with 0x10 (0x80 for controller type 3)
  std::uint16_t decisionB = 0;   // +0x48
  std::uint16_t cancelB = 0;     // +0x4A
  std::uint32_t controllerType = 0;   // +0x14: the controller's type (0 digital, 2 the pressure-sensitive analog pad): the row of the player's set-up the pad is driven by (K8 U4d)
};

// The two ports of the game's pad driver (the original has four records, the menus read the first two).
using PadWordsPair = std::array<PadWords, 2>;

}  // namespace kamata::flow
