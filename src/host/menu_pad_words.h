#pragma once
// The pad's words as the flow carries them (`flow::PadWords`) in the kit's type (`ui::menu::MenuPad`): the one conversion the menus' screen and the race's pause both make.
#include "flow/pad_words.h"
#include "ui/menu/kit/menu_pads.h"

namespace kamata::host {

inline ui::menu::MenuPad menuPadOf(const flow::PadWords& w) {
  ui::menu::MenuPad pad;
  pad.held = w.held;
  pad.previous = w.previous;
  pad.pressed = w.pressed;
  pad.released = w.released;
  pad.repeat = w.repeat;
  pad.counter = w.counter;
  pad.decision = w.decision;
  pad.cancel = w.cancel;
  pad.decisionB = w.decisionB;
  pad.cancelB = w.cancelB;
  pad.controllerType = w.controllerType;   // 0 for the keyboard's digital pad, 2 for a gamepad (K8 U4d; before, docs/status/k8/h0.md: always a digital pad)
  return pad;
}

}  // namespace kamata::host
