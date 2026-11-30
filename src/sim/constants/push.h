#pragma once
// The game's constants of the two pushes that act on a car's heading (docs/behaviour/simstate.md 7.6): the cornering push of the player's car (0x2023E0) and the
// lateral push of a computer driver's (0x204A80).

namespace kamata::sim {

struct CorneringConstants {
  float foldAt, foldFrom;     // the bearing is folded to foldFrom - bearing from foldAt up
  float tuneScale;            // times the tuning's first number, over a half turn in degrees, is the limit between the two pushes
  float smallScale, largeScale;
  float slowScale;            // a car under kSlowBelow pushes less by its speed times this
  float slideScale;           // times the factor is the first limit of the sideways part
};

struct LateralPushConstants {
  float foldAt, foldFrom;
  float smallBelow;
  float smallScale, smallExtra;
  float largeScale, largeExtra;
  float slowScale;
};

}  // namespace kamata::sim
