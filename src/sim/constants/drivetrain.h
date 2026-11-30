#pragma once
// The game's constants of the drivetrain (0x206EC0 and the player's step; docs/behaviour/simstate.md 7.6): the engine's and the gearbox's words, the two pedals'
// and the launch assist's, from the data section. The time step and the game mode they also depend on are the `World`'s (world.h), not copied into each part.
#include "sim/brake_force.h"
#include "sim/engine.h"
#include "sim/gearbox.h"

namespace kamata::sim {

// The throttle ramp rises by the time step over `riseDivisor` and the output falls by it over `fallDivisor`.
struct ThrottleConstants {
  float riseDivisor, fallDivisor;
};

// The launch assist's constants of the game.
struct LaunchConstants {
  float straightScale, straightDivisor, squaredScale, squaredDivisor;
  float ratio;  // the car's `ratio` is set to it every tick
};

struct DrivetrainConstants {
  EngineConstants engine;
  GearboxConstants gearbox;
  ThrottleConstants throttle;
  BrakeForceConstants brake;
  LaunchConstants launch;
};

}  // namespace kamata::sim
