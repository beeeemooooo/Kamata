#pragma once
// The handling data a car points at (the car's `handling` reference): the numbers that tune the steering and the force limit. A record kind of its
// own (docs/behaviour/simstate.md 7.10.1 d): read only by the tree, built from the disc by the loader of K2. The table is
// docs/behaviour/fields-handling.md, the field map tests/v1/thunks/handling_map.h.
namespace kamata::sim {

struct Handling {
  float speedCap;      // the speed above which the steering tuning stops changing (0x20A0B8)
  float base;          // the steering tuning's base blend
  float response;      // the tuning's steps are divided by it
  float timeConstant;  // the steering angle rate follows the steering value over this (0x210860, 0x210958)
  float limitFactor;   // times half the mass and a global: the force the demand is limited to (0x210E70)
  float lateralGain;   // times the car's lateral value is added to `base`
};

}  // namespace kamata::sim
