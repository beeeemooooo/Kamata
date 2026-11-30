#pragma once
// A developer's tool, NOT the game's behaviour (V8 option B, register D2013): ends the race the player is in as a win, so that one sitting can play a career from a new save to the ending. It is called by the
// host between two ticks, only in a run started with `--dev-win-key`, and changes the state the way the player's own finish would have: the race's own rules then run in the next tick (the finish at
// `stepPlayerLap`, the exit word, the voice, the results' facts), so nothing after it knows the difference.
//
// What it writes: the first player's car gets the last lap (`Car::lap` = the laps of the race) with its course key moved forward by whole rings (`segmentKey`, `trackKey`: the same place on the course, so
// that the next tick's checkpoint step takes it over the line) to a key past every other car's, which makes its place first (the rank is the order of the keys, `stepRankCars`, which the finish reads);
// and the lap tables: the laps the car has not driven get a time (`lapFrames`, `lapMilliseconds`), which is the larger of the average of its completed laps and a minute (`kDevWinLapFrames`: not a record no
// one could set), the lap it is in the larger of its own time so far and that. The opponents are left where they are; they are behind. Nothing else of the state is written.
#include <optional>
#include <string_view>

#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

inline constexpr std::int32_t kDevWinLapFrames = 60 * 60;   // the least a lap that was not driven is given: a minute of ticks

// Makes the first player's race a win at the next tick. Nothing is written and the reason is returned when the race cannot be won this way: it has left or is paused, it is not in its racing phase (the
// flyover, the countdown, the finish itself), it has no single first player, the player has already finished its laps, or its mode has no finish by laps (Free Run, the 99 trial, the two-player race, Pac-Man, the demo).
std::optional<std::string_view> devWinRace(SimState& state, const SimData& data);

}  // namespace kamata::sim
