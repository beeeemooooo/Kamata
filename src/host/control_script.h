#pragma once
// The controls of a run that no one plays (ours, `--press BUTTON@TICK`): a list of presses, each a button held for `kPressTicks` flow ticks from a given tick, which the lead-in hands to the screens as the player's controls
// when the run has none of its own (a hidden window). It lets a test walk the whole flow, from the title through the menus and a race and its pause back to the menus, in a window that is never shown. The tick is the
// flow's (`flow::Flow::ticks`: every mode, from the program's first tick). Pure: no clock, no device.
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "host/control_state.h"

namespace kamata::host {

// `View` is the race's view button (the pad's Triangle, `ControlState::triangle`). The menus read none, so it means something only in a race: the paused-race shot's `--race-press` hands it to the race (`--race-press view@T` of `--race` is not this script: `RaceOptions::viewPressTicks`).
// `Circle` is the menus' Circle alone (the music player's exit; the keyboard's Escape presses it with the cancel, the script's `escape` does not).
enum class ScriptedButton : std::uint8_t { Start, Confirm, Back, Escape, Up, Down, Left, Right, Square, View, Circle };

struct ScriptedPress {
  ScriptedButton button = ScriptedButton::Start;
  std::uint64_t tick = 0;
};

// How long a press is held: long enough for a menu that reads edges to see it, short enough that a second press of the button a few ticks after the first is a second press.
inline constexpr std::uint64_t kPressTicks = 3;

// The button a name stands for (`start`, `confirm`, `back`, `escape`, `up`, `down`, `left`, `right`, `square`, `circle`, `view`), or none.
inline std::optional<ScriptedButton> scriptedButtonOf(std::string_view name) {
  struct Named {
    std::string_view name;
    ScriptedButton button;
  };
  static constexpr Named kNames[] = {{"start", ScriptedButton::Start}, {"confirm", ScriptedButton::Confirm}, {"back", ScriptedButton::Back}, {"escape", ScriptedButton::Escape},
                                     {"up", ScriptedButton::Up},       {"down", ScriptedButton::Down},       {"left", ScriptedButton::Left}, {"right", ScriptedButton::Right},
                                     {"square", ScriptedButton::Square}, {"circle", ScriptedButton::Circle},
                                     {"view", ScriptedButton::View}};   // the game's Square (D1622: the pause's sound page edit mode); the race's view button
  for (const Named& named : kNames) {
    if (named.name == name) return named.button;
  }
  return std::nullopt;
}

// The controls at flow tick `tick`: every press whose button is held then. Start is `start`, Confirm is `confirm`; Escape sets both `escape` and `back` (as the keyboard's Escape does). (Inline: the lead-in, which every screen test
// includes, reads it.)
inline ControlState scriptedControls(std::span<const ScriptedPress> presses, std::uint64_t tick) {
  ControlState controls;
  for (const ScriptedPress& press : presses) {
    if (tick < press.tick || tick >= press.tick + kPressTicks) continue;
    switch (press.button) {
      case ScriptedButton::Start: controls.start = true; break;
      case ScriptedButton::Confirm: controls.confirm = true; break;
      case ScriptedButton::Back: controls.back = true; break;
      case ScriptedButton::Escape: controls.escape = controls.back = true; break;
      case ScriptedButton::Up: controls.up = true; break;
      case ScriptedButton::Down: controls.down = true; break;
      case ScriptedButton::Left: controls.left = true; break;
      case ScriptedButton::Right: controls.right = true; break;
      case ScriptedButton::Square: controls.square = true; break;
      case ScriptedButton::View: controls.triangle = true; break;
      case ScriptedButton::Circle: controls.circle = true; break;
    }
  }
  return controls;
}

}  // namespace kamata::host
