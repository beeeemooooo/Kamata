#pragma once
// `sim::stepLightTrails`: the light trails' step after the tick (docs/behaviour/render-trails.md 1.3; light_trails.h has the record). It reads the state the tick ended in, the camera's, the draw selection's
// and the cars' data, writes the picture's record (`LightTrails`) and, through the D73 precedent (`applyTint`, `grantParticles`), the update's state the draw writes: the view's trail levels and the ring's
// counter (register row D411).
#include "sim/camera_state.h"
#include "sim/car_draw_frame.h"
#include "sim/draw_data.h"
#include "sim/draw_select.h"
#include "sim/light_trails.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// `frames`: the tick's draw frame of every car (`carDrawFrames`, made once by the caller; the trail's matrix is the frame's body matrix, D81).
// `lampRefreshed`: the camera's step asked for a refresh this tick (`CameraState::lampRefresh` changed: `0x200E28` -> `0x229020`). Every listed slot is asked to refresh; then, in the order the draw selection hands
// the cars over (`DrawSelection::handed`), the viewer's slot (the view's) when the viewer is handed over (`0x229138(view, view)`), and each car's entry is written (`0x229290`). The viewer's refresh is `selection.refreshesViewer` (false for the demo, whose wrapper 0x2191F8 has no such call). Throws `SimFault` for a car that has no listed
// status slot, for a viewer whose slot is not the view's and for a counter outside 0 to 15 when a car is drawn after a refresh-free tick; on a refusal the record and the state stay as they were.
// `view` is the view's bank (0, or 1 for the second view of the two-player race, K6 M2: its ring, its trail levels `trailLevels[1]` and its viewer's status slot 1: `0x229138(1, 1)`); the ring's counter is the one word both passes share.
void stepLightTrails(LightTrails& trails, SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const DrawSelection& selection, const CameraState& camera, bool lampRefreshed, std::int32_t view = 0);

}  // namespace kamata::sim
