#pragma once
// Whether the menus' 3D scene holds a car a screen waits for (K8 G2, docs/status/k8/g2.md 3): the garage's car loads (`0x274240(model, -1, -1, index)`) are the game's NOW LOADING; the host answers them only when the
// scene's car set has that model in that slot and is whole on the GPU, so the car view never opens on an empty platform. The car select's loads wait the same way for its whole plan (`planState`,
// docs/status/k8/playtest-2-select.md), so the list's camera never opens before its cars. Implemented by the window's scene painter (`live::MenuScenePainter`); a host with none
// answers at once. The painter publishes after the install step of each picture, so the answer may be one picture behind a new plan; the menus' tick and the pictures run on one thread in both runs today (the
// state is atomic so that a run that splits them stays correct). Which loads wait is the screens' table `ui::menu::sceneLoadGates`. The risk: the state moves only when the painter draws a picture, so a host that
// runs the menus' ticks with a gate but draws no picture (or stops drawing) would hold those loads, and the game's NOW LOADING, for good; a host that draws no 3D uses no gate.
#include <cstdint>

namespace kamata::host {

class MenuCarGate {
 public:
  enum class State : std::uint8_t {
    Waiting,       // the set is being built or put on the GPU: the load is not answered yet
    Ready,         // the installed set holds the model in the slot
    Unavailable,   // the set will never hold it (its build failed, or the slot is past the cars a set holds: D1857): answered at once, the view shows what it has
  };
  virtual ~MenuCarGate() = default;
  virtual State carState(std::uint32_t slot, std::uint32_t model) const = 0;
  // Playtest 2.3: the car select's last load (`0x2694D0` case 6, resource 0x2F4) waits for the whole set its plan names (the list's cars and the engines of its loads): Ready when the installed set holds all of it and
  // is whole on the GPU, Unavailable when that plan's build failed, else Waiting (also before any plan is named). Limit: the answer is for the plan of the last picture drawn, not tied to the screen's own plan; a
  // screen that reached its last load before a picture showed its plan (ticks run with no picture between) could be answered by an earlier set's Ready. The car select names its plan at least 13 ticks before (D1980).
  virtual State planState() const = 0;
};

}  // namespace kamata::host
