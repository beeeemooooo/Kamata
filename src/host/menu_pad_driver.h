#pragma once
// The menus' pad (K8 H0, docs/status/k8/u0c2.md section 3.1): the player's controls of a tick as the game's pad records the menus read. One record per port (`sim::Pad`, the race's own presented pad, and the
// menus' words `sim::PadMenuWords`) for the life of the program, because the unchanged counter and the last tick's buttons are state; a port with nobody at it is cleared as the game's pad step clears it.
// The result is `flow::PadWords` for both ports, which the lead-in hands the menus in `ScreenInput::pads`. All inline: the lead-in (which every screen test includes) steps it.
//
// The mapping is the menus' own and not the race's (`controllerSamples`): a pad's Start is 0x800, Cross (the decision) 0x40, Triangle (the cancel) 0x10 and the four directions; the race's pedals (the keyboard's
// up and down keys are its accelerator and brake) are not buttons here, or every press of an arrow would also decide. No analog report: a menu reads buttons only.
// This file includes the simulation and not the view (CheckLayering).
#include <array>
#include <cstdint>
#include <optional>

#include "flow/pad_words.h"
#include "host/control_state.h"
#include "sim/pad_driver.h"
#include "sim/pad_menu_words.h"
#include "sim/pad_record.h"
#include "sim/pad_sample.h"

namespace kamata::host {

// The game's button bits the menus read (docs/behaviour/menus.md 2 and sim/pad_input.h): the four directions, Start, Cross (the decision) and Triangle (the cancel).
inline constexpr std::uint16_t kMenuSquare = 0x0080;   // the pause's sound page (edit mode)
inline constexpr std::uint16_t kMenuCircle = 0x0020;   // the music player's exit (no other screen reads it)
inline constexpr std::uint16_t kMenuUp = 0x1000, kMenuRight = 0x2000, kMenuDown = 0x4000, kMenuLeft = 0x8000, kMenuStart = 0x0800, kMenuCross = 0x0040, kMenuTriangle = 0x0010;

namespace menu_pad_detail {

inline std::uint16_t buttonsOf(bool up, bool down, bool left, bool right, bool start, bool confirm, bool back, bool square = false, bool circle = false) {
  std::uint16_t buttons = 0;
  if (square) buttons |= kMenuSquare;
  if (circle) buttons |= kMenuCircle;
  if (up) buttons |= kMenuUp;
  if (down) buttons |= kMenuDown;
  if (left) buttons |= kMenuLeft;
  if (right) buttons |= kMenuRight;
  if (start) buttons |= kMenuStart;
  if (confirm) buttons |= kMenuCross;
  if (back) buttons |= kMenuTriangle;
  return buttons;
}

inline flow::PadWords wordsOf(const sim::Pad& pad, const sim::PadMenuWords& w) {
  flow::PadWords out;
  out.held = pad.buttons;
  out.previous = pad.lastButtons;
  out.pressed = w.pressed;
  out.released = w.released;
  out.repeat = w.repeat;
  out.counter = w.counter;
  out.decision = w.decision;
  out.cancel = w.cancel;
  out.decisionB = w.decisionB;
  out.cancelB = w.cancelB;
  out.controllerType = pad.scheme;
  return out;
}

}  // namespace menu_pad_detail

// The pressure-sensitive analog pad's type (the DualShock 2: what the race presents for a gamepad, `controllerSamples`).
inline constexpr std::uint8_t kMenuAnalogPadType = 2;

// The first player's controls as the menus' pad sample, plugged in at port 0: a digital pad (type 0) for the keyboard, the DualShock 2 (type 2) for a gamepad, as the race presents them (K8 U4d: the controller pages
// choose their pages by the type, and the race drives the pad by the row of its type). `confirm` is the decision (Cross), `start` the game's own Start button, `back` the cancel (Triangle).
inline sim::PadSample menuSampleOf(const ControlState& controls, bool withSquare = false) {
  sim::PadSample pad;
  pad.present = true;
  pad.type = controls.gamepad ? kMenuAnalogPadType : 0;
  pad.buttons = menu_pad_detail::buttonsOf(controls.up, controls.down, controls.left, controls.right, controls.start, controls.confirm, controls.back, withSquare && controls.square, controls.circle);
  return pad;
}

// The second player's, when someone is at the second port (a second gamepad is plugged in, or a key or button of `second` is down): a digital pad at port 1; otherwise the port is empty (as the reference machine's
// records have it in every walk but the VS menu's).
inline sim::PadSample menuSecondSampleOf(const SecondPad& second) {
  sim::PadSample pad;
  const bool any = second.left || second.right || second.up || second.down || second.start || second.confirm || second.back;
  if (!any && !second.connected) return pad;
  pad.present = true;
  pad.buttons = menu_pad_detail::buttonsOf(second.up, second.down, second.left, second.right, second.start, second.confirm, second.back);
  return pad;
}

class MenuPadDriver {
 public:
  // One tick. `controls` empty: a run that must be reproducible and has no script, whose pads are idle but plugged in (the game's menu would see a pad with nothing pressed).
  // `withSquare`: the Square button is read (the race's pause, whose sound page uses it); the front end's screens never see it.
  flow::PadWordsPair step(const std::optional<ControlState>& controls, bool withSquare = false) {
    const ControlState idle;
    const ControlState& live = controls ? *controls : idle;
    const std::array<sim::PadSample, sim::kPadCount> samples = {menuSampleOf(live, withSquare), controls ? menuSecondSampleOf(live.second) : sim::PadSample{}};
    flow::PadWordsPair out{};
    for (std::size_t port = 0; port < sim::kPadCount; ++port) {
      if (samples[port].present) {
        sim::presentPad(pads_[port], samples[port]);
        sim::stepPadMenuWords(words_[port], pads_[port]);
      } else {
        sim::clearPad(pads_[port]);
        sim::clearPadMenuWords(words_[port]);
      }
      out[port] = menu_pad_detail::wordsOf(pads_[port], words_[port]);
    }
    return out;
  }

  // The records as the last step left them, for the tests and the browser.
  const std::array<sim::Pad, sim::kPadCount>& pads() const { return pads_; }
  const std::array<sim::PadMenuWords, sim::kPadCount>& words() const { return words_; }

 private:
  std::array<sim::Pad, sim::kPadCount> pads_{};
  std::array<sim::PadMenuWords, sim::kPadCount> words_{};
};

}  // namespace kamata::host
