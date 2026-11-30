#pragma once
// The draw selection's result, held BESIDE `SimState` (K3 plan 3.2; docs/behaviour/draw-select.md): what the original's draw driver (0x218968) decides each tick from the
// state the tick ended in and the camera. `sim::step` and the K1 replay hashes do not see it; `stepDrawSelection` runs after `stepCamera` (the original runs the draw
// after the camera driver, in the same tick), and `grantParticles` writes the one result the next tick's update reads into the car records.
#include <array>
#include <cstdint>

#include "sim/car_cull.h"
#include "sim/draw_data.h"
#include "sim/draw_select_fog.h"
#include "sim/draw_select_particles.h"
#include "sim/draw_select_light.h"
#include "sim/draw_select_reflection.h"
#include "sim/race.h"

namespace kamata::sim {

// The blocks a view draws from one list, nearest first (docs/behaviour/draw-select.md 2): the count and the number of near ones, each at most `kMaxVisibleBlocks`.
struct VisibleBlocks {
  std::uint32_t count = 0;
  std::uint32_t nearCount = 0;
  std::array<std::uint16_t, kMaxVisibleBlocks> blocks{};
};

struct DrawSelection {
  VisibleBlocks blocks;                                  // the course blocks the view draws: 0x1DE08A0 (the counts) and 0x1DE08A8 (the numbers)
  std::array<bool, kMaxRaceCars> handedToCarPass{};      // the cars 0x218968 hands to 0x201540 this tick: their particle permission (+0xD7E) is 1 after it
  std::array<bool, kMaxRaceCars> lit{};                  // the cars 0x22AC88 lights this tick (the viewer and the computer cars), when the draw data holds the course's light
  std::array<CarLight, kMaxRaceCars> light{};            // theirs: the matrices the car is drawn with and its tint (+0x460); only the `lit` ones are meaningful
  std::array<CarCull, kMaxRaceCars> cars{};              // the cull and level of detail of the cars handed to the car pass (0x226EB0), while the camera has a pose; only the `handedToCarPass` ones are meaningful
  std::array<CarReflection, kMaxRaceCars> reflection{};  // the reflection map's facts of the cars handed to the car pass (0x226298, 0x20C790), while the camera has a pose (as `cars`); only the `handedToCarPass` ones are meaningful
  Fog fog;                                               // the fog the view draws with: 0x334D7C, 0x334D9C and 0x1DE0880, set from the viewer's node (every tick of a viewed race)
  std::int32_t viewer = -1;                              // the pool index of the car of view 0 (the simulation's own check of the race's first view; the adapter uses it)
  bool refreshesViewer = true;                           // ours: the viewer's trail slot is asked to refresh when it is handed over (0x218968's call: a race's; the demo's wrapper has none)
  bool posed = false;                                    // ours: the camera has a pose (not the intro's): until then `blocks` is empty and the cars' permission is the intro's
  HandedCars handedOrder;                                // the same cars as `handedToCarPass`, in the order 0x218968 hands them over (the viewer first): the order the car pass draws them and the trail bank is written in
  // ours: the list `blocks` was taken from (the section and octant of the viewer and the camera) and the view's layout word that picked its counts, for the view's own longer reach (`draw_reach.h`). Derived from the
  // camera and the viewer, which are hashed, so they are not mixed into `hashDrawSelection`; meaningful only while `posed`.
  std::int32_t listSection = 0, listOctant = 0, listDetail = 0;
};

}  // namespace kamata::sim
