#pragma once
// The game's constants of the stages that read the course (docs/behaviour/simstate.md 7.6): the scales and thresholds the course look-ups use, the key's rate and
// the detour's speed. The course's sizes (the node count, the ring) and its direction are the `World`'s (world.h), not words of these records.
namespace kamata::sim {

// 0x20A270 (the cell the point is in): the scale of the outer points' offsets, the threshold of the search and the scale of the lane points' offsets.
struct CellConstants {
  float cellScale, threshold, laneScale;
};

// 0x20BFB0: the scale of the key's rate.
struct TrackConstants {
  float rateScale;
};

// 0x204338: the speed a car must pass for the detour.
struct DetourConstants {
  float speedFloor;
};

// 0x20AFB0 (the walk to the car's segment, 0x219C18 and 0x20C230): the scale of the halfwords of the edge offsets and the threshold the cross products must reach.
struct LocateConstants {
  float scale;
  float threshold;
};

}  // namespace kamata::sim
