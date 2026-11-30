#pragma once
// The cars' light trails, the picture's record (docs/behaviour/render-trails.md; K3b B3d, register D411 to D416): what the car pass's trail bank (`0x229290`) keeps from one tick to the next that nothing in
// the update tree reads. The eight past matrices of each car and the refresh flags are held beside the state in `ViewRun`, stepped after the tick by `stepLightTrails` (light_trails_step.h) and in no hash
// of the state (D52); the levels, the reset's clearing and the ring's counter the same step writes are the update's state (`Facts::trailLevels`, `GlobalWords::trailCounter`, D411).
// The matrix kept is the car's draw matrix times the camera's world-to-view matrix (the lamp's place in the view of its tick, aspect-free), moved towards the eye by the pull the original's depth bias
// makes (`trailPull`, trail_levels.h), so that a ribbon drawn from it follows where the lamp was on the screen and is depth-tested as the original's is.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "sim/race.h"
#include "sim/status_slot.h"
#include "sim/trail_fade.h"

namespace kamata::sim {

static_assert(kStatusSlotsMax == static_cast<std::int32_t>(kTrailSlots), "a ring for each status slot and a table of levels for each");

struct TrailEntry {
  core::Mat4 localToView{};   // the car's draw matrix times the world-to-view matrix, its x, y and z lanes moved towards the eye
};

struct TrailRing {
  std::array<TrailEntry, kTrailEntries> entries{};
  std::uint8_t written = 0;    // bit e: entry e holds a matrix the draw wrote (the others are the zero matrix of a ring the draw has not filled yet, whose ribbons the original's strip program drops)
  bool resetPending = false;   // the game's flag at +0x46 of the bank's first entry: a refresh asked for, taken by the slot's next car in the car pass
};

struct CarTrail {
  bool drawn = false;          // the car's ribbons are drawn this tick: the camera has a pose and not all three channels are finished
  std::uint8_t newest = 0;     // the entry this tick's draw wrote (the counter over two, as it was when the car was drawn)
};

struct LightTrails {
  std::array<TrailRing, kStatusSlotsMax> rings{};   // by status slot (`CarBody::player`, the game's +0x4B0)
  std::array<CarTrail, kMaxRaceCars> cars{};        // by pool index
};

}  // namespace kamata::sim
