#pragma once
// The race `kamata --race` runs when it is given no replay (ours, docs/behaviour/host-race.md 3): a one-player race on the first course the menu offers, 13 computer cars, three laps,
// with the player's car painted in colours designed for it (the game's own paint tables stay on the disc; these four are ours).
#include <cstddef>

#include "host/race_start.h"
#include "host/vibration.h"
#include "sim/pad_setup.h"

namespace kamata::host {

// The words that start the designed race: the menu words of a single-player race of mode 0 (the values the owner's recorded race has, which are a menu choice and no data of the game),
// the player's own colours, the countdown at the second tick (the intro camera is K6's), a fixed seed and library random state, and the frame word from 0.
RaceStart defaultRaceStart();

// The pad setups of a race played from the controllers: the game's own setup record for both players (the owner's recorded races have it), the vibration on or off as the setup's switch says.
// A run that is heard and played by hand has it on; the deterministic, headless and replayed runs have it off (their pads are idle, and a replay carries its own setups). Ours is only the choice of the switch.
// The two-player race (mode 6, 1P vs 2P, K6 H1a): the designed race's course and laps with two cars and no computer car, the first player's designed red and the second's designed blue. The menu words are the
// ones the oracle's `k6-two` recording holds for the loader (class word 0: two cars), with the second player's car ours (the recording's was zero words).
RaceStart twoPlayerRaceStart();

sim::PadSetups defaultPadSetups(Vibration vibration = Vibration::Off);

// The scheme a wheel drives by (controller_sample.cpp: the pad type 3) and its buttons made the DualShock's (R1 and L1 the gears, Triangle the view, L2 and R2 the look back), as the wheel buttons
// page binds them: the game's record has the gears on the d-pad and the look back on L1 and R1 there. Both the designed setups and the menus' edited ones get it.
inline constexpr std::size_t kWheelScheme = 3;
void useWheelButtons(sim::PadSetup& setup);

}  // namespace kamata::host
