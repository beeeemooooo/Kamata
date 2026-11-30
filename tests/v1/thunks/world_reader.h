#pragma once
// The world of a call (sim/world.h) read from the guest's memory, for the thunks and for the loader of the test: the game's time step, the race's words and the
// course's sizes, each at the address the groups' headers name. One reader for all stages, so that no stage's reader repeats a word.
#include <cstdint>

#include "body_forces_globals.h"
#include "course_globals.h"
#include "driver_globals.h"
#include "segment_record.h"
#include "sim/race_mode_rules.h"
#include "sim/world.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1::globals {

inline sim::World gameWorld(Call& call) {
  sim::World world;
  world.timeStep = timeStep(call);
  world.carDrawDivisor = call.readFloat(call.globalPointer() - kRandomFractionDivisorFromGp);
  world.gameMode = call.readS32(world::kMode);
  world.courseSub = call.readS32(kGameState);
  world.frameCounter = call.readS32(kFrameCounter);
  world.worldCount = call.readS32(kWorldCount);
  world.raceMode = sim::checkedRaceMode(call.readS32(kRaceMode));
  world.lapThreshold = call.readS32(kRaceLaps);
  world.leader = call.readU32(kLeaderCar);
  world.surfaceWord = call.readU32(world::kSurfaceWord);
  world.reverse = call.readU32(kCourseDirectionWord);
  world.slipstreamStrength = call.readFloat(kSlipstreamStrength);
  world.rubberBand = call.readS32(kRubberBandSwitch) != 0;
  world.nodeCount = nodeCount(call);
  world.ring = call.readS32(call.globalPointer() - kKeyRingFromGp);
  return world;
}

}  // namespace kamata::v1::globals
