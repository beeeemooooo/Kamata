#pragma once
// What the race camera's modes 1 to 3 of 0x200518 keep from one tick to the next (camera_modes.h), beside `CameraState` and not in it (so that the camera hash and the replay hashes do not see it): one record for
// each view, held where the view's `CameraState` is (`ViewRun`, `ViewPass`). The mode 0 and the replay's free views keep none.
#include "sim/race_camera_constants.h"

namespace kamata::sim {

// The chase camera's filter (mode 1): three angles the camera follows the car's by, the game's words at 0x1DBFBC0 + 0x10 * view (x, y, z and a fourth lane). The first tick of the mode, the one with the
// view button's press (`CameraState::viewChanged`), starts it from the car's angles; the fourth lane is only ever written with a stack word added to it (the original's vector add takes four lanes), not read as a
// number by anything but the camera's angles' w lane, so it is the one word of the mode that is not a pure function of the race: `stepChaseFilter` takes the stack word as an input (`RaceCameraUntracedWords`).
struct ChaseFilter {
  float x = 0.0f, y = 0.0f, z = 0.0f, fourthLane = 0.0f;
};

struct RaceCameraModeState {
  ChaseFilter chase;          // mode 1: 0x1DBFBC0 + 0x10 * view
  float aboveHeight = 0.0f;   // mode 2: 0x333B04, the camera's height above the car: the held buttons 4 and 1 lower and raise it by 1.0 a tick after it is used (one word for both views; the mode has no second view)
  // OURS (the extra chase camera, `ViewButtonRule::ExtraChaseCycle`): mode 1 is posed farther back (`ChaseInput::farChase`, camera_modes.h). Only that rule sets it, on the press that follows the one into the chase camera; the press after
  // it clears it with the game's toggle back to the view from the car. The game's words (the mode word above all) are those of a chase camera either way.
  bool extraChase = false;
};

// The state of a view at the start of a race: the filter is only read after its start, and the height holds the executable's word.
inline RaceCameraModeState makeRaceCameraModeState(const RaceCameraConstants& constants) {
  RaceCameraModeState state;
  state.aboveHeight = constants.aboveHeightAtLoad;
  return state;
}

}  // namespace kamata::sim
