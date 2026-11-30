#pragma once
// The game's constants of the stages that end in particles, sparks or the excursion's mark (docs/behaviour/simstate.md 7.6), from the data section. The time
// step, the course's size and its direction are the `World`'s (world.h).

namespace kamata::sim {

// 0x203CF8: the game's two speed floors.
struct WheelParticleFloors {
  float first, second;
};

// 0x209658: the point the dump timer releases below.
struct DumpTimerConstants {
  float releaseBelow;
};

// 0x206A18: the speed floor of the excursion.
struct ExcursionConstants {
  float speedFloor;
};

// 0x203BD0: the speed above which a car throws sparks.
struct SparkTriggerConstants {
  float speedLimit;
};

}  // namespace kamata::sim
