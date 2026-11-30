#pragma once
// The pad's words as the menus read them (docs/behaviour/menus.md 2): one record per port, written each update by the game's pad driver (`sim`'s port of it, `host` runs it); the menus read edges and the repeat
// word, never levels. The fields are the record's (`0x368380 + port * 0x90`), by name.
#include <array>
#include <cstdint>

namespace kamata::ui::menu {

struct MenuPad {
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
  std::uint32_t controllerType = 0;   // +0x14: the controller's type word (the hint strip's glyphs differ for type 3)
  // K8 K5 (additive): the two words the car select's drawing (`0x266F40`) reads. Both are in the pad block the trace holds.
  std::uint32_t mode = 0;        // +0x10: the controller's mode (4 for a digital pad in W1; 5 is tested)
  std::uint8_t stick = 0;        // +0x28: the stick's byte (about 0x77 centred in W1; the car select's scroll tests it against 0x40, 0x60, 0xA0 and 0xC4)
  // K8 U4 (additive): the pad's identification word (+0x0C: 0x6E for the pad of the W2 walk). The options menu opens a controller page only when it is 0x6E and the pad is connected (`mode` 1 or more).
  std::uint32_t id = 0;
  // K8 U4d (additive): what the controller pages' bars show live. `pressureA` and `pressureB` are the pad record's +0x8C and +0x8D (the throttle's and the brake's pressure pages draw them), `steer` the pad step's
  // steering byte (`0x334D40 + port * 2`, signed: the steering page's bar). The host does not lend them (they stay 0: register D2011); the walks read them from the trace.
  std::uint8_t pressureA = 0;
  std::uint8_t pressureB = 0;
  std::int8_t steer = 0;
};

struct MenuPads {
  std::array<MenuPad, 2> pad{};
};

// The repeat word's direction bits that the list helpers read.
inline constexpr std::uint16_t kPadUp = 0x1000;
inline constexpr std::uint16_t kPadRight = 0x2000;
inline constexpr std::uint16_t kPadDown = 0x4000;
inline constexpr std::uint16_t kPadLeft = 0x8000;

}  // namespace kamata::ui::menu
