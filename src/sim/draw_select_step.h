#pragma once
// `sim::stepDrawSelection` and `sim::stepDemoDrawSelection`: the draw driver's decisions for one view of a race (the first view; the second view of the two-player race), and the demo wrapper's (docs/behaviour/draw-select.md; K3 plan 3.2). It reads the state the tick ended in,
// the camera of the tick and the course's draw data, and writes only the selection. `grantParticles` then stores the one result the update reads on the next tick (the cars'
// particle permission, `Car::particlesAllowed`) into the state: the only write of draw-side code into `SimState` (K3 plan 3.2's counterpart for a field the tree reads, register
// row D73). Throws `SimFault` for what the selection does not take: a view the race does not have (the mirror view of one player) and a replay's camera (0x241BB8, K6).
#include <cstddef>

#include "sim/camera_state.h"
#include "sim/car_draw_frame.h"
#include "sim/course_data.h"
#include "sim/draw_data.h"
#include "sim/draw_select.h"
#include "sim/draw_select_course.h"
#include "sim/draw_select_particles.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The words the stage reads, from the state: the viewed car's node, the camera's heading, the race's lists. Public for the lockstep and the V0, which fill it from the original's
// memory (tests/v4/select_memory.h).
struct DrawSelectInput {
  std::int32_t viewerNode = 0;
  std::int32_t nodeCount = 0;
  float heading = 0;
  std::int32_t detail = 0;           // 0x334DD8: the view's layout id: 0 for the race's single view, 2 and 3 for the two views of the two-player race (K6 M2)
  ParticleViewInput particles;
};

// How a demo's draw differs from a race's (docs/behaviour/flow.md 5.4; the per-car loop of 0x2191F8): the pool index of the car the camera follows, and whether a shot makes the picture (and not the race
// camera's view from the car). The demo has no player: the viewer is the followed car, every car of the race's list is lit, the followed one is handed to the car pass only while a shot makes the picture, and the
// cars' level of detail is the row of the profile 4 (the followed car) or 5 (the others) while a shot does, 0 otherwise.
struct DemoDraw {
  std::size_t followed = 0;
  bool shot = false;   // `demoShotShows`: false for the replay's free view 2 (mode 2) also, where the game's 0x241C08 answers 1 and the node is the car's own
};

// A race's selection (`silence` is nonzero in a demo or a replay: refused here), and the demo race's (`stepDemoDrawSelection`): two inputs over one core (light, fog, blocks, reflections, cull). The race's `view` defaults to the first.
// `view` is 0, or 1 for the second view of the two-player race (the viewer is `playerList[view]`, the other player is handed over first, the level of detail is the split screen's row, K6 M2).
// `frames` is the tick's draw frame of every car (`carDrawFrames`, made once by the caller: the cull reads the body matrix from it, register D81).
void stepDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, std::int32_t view = 0);
void stepDemoDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, const DemoDraw& demo);
// The one-player race's rear-mirror view (`0x218968(1)`), over the mirror's camera (`stepMirrorCamera`): the first view's cars without the viewer, the level of detail's profile 1, the blocks of the layout 1.
void stepMirrorDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& mirrorCamera);

// After the tick: the tint 0x22AC88 left in each car it lit goes into the car's three colour values (`Car::tint`), which the next tick's particles are coloured with.
void applyTint(SimState& state, const DrawSelection& selection);

// After the tick: every car the draw handed to the car pass has its particle permission set, as 0x201540 does. Cars the draw did not hand over keep what the update left.
void grantParticles(SimState& state, const DrawSelection& selection);

}  // namespace kamata::sim
