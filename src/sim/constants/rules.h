#pragma once
// The game's constants of the race's rules (docs/behaviour/rules.md): the length of a tick the lap clock counts in. (The race clock's own step, 0x214738's, is the
// game's time step; both words hold 1/60 in the game's data section.)
namespace kamata::sim {

// 0x2146B0: the float the lap clock's ticks are multiplied by to make seconds (gp - 0x590C: a word the boot code makes, 1/60 in both recordings; the loader takes
// the time step's value, assumed).
struct RulesConstants {
  float lapClockStep;
};

}  // namespace kamata::sim
