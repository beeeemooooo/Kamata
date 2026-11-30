#pragma once
// What the race's rules stages share (K3 S2, docs/behaviour/rules.md): what they read besides the race and the cars (`RulesView`), what a stage answers when it
// cannot go on (`RulesOutcome`, which `race_step.cpp` turns into a refusal), the callees they ask for (`RulesCallees`), and the names of the race modes and game
// modes they tell apart. Roles are assumed from the arithmetic.
#include <concepts>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/car_record.h"
#include "sim/checkpoint_stage.h"
#include "sim/rules_data.h"

namespace kamata::sim {

// The sign table (`Race::signTimers`, from 0x9B4 in the world record) the original reaches as `(&DAT_01dc09c4)[2p]` and its neighbours, for player 0: the value the lap sign
// shows, the one the gain sign shows (negated), the lap sign's countdown and the gain sign's. `kSignTicks` is how long a sign stays up.
inline constexpr std::size_t kSignShown = 0, kSignRaise = 1, kSignTarget = 4, kSignHold = 5;
inline constexpr std::int32_t kSignTicks = 0x168;
inline constexpr std::int32_t kExtensionTicksPerMinute = 60, kExtendedLimitCap = 0x1733;   // 0x2149E0's time extension: a table byte's minutes in ticks, and the most the limit may reach

// The game modes (world +0x10) the flow moves through: the flyover (the intro), the countdown, the start, racing, the finish, the results and what follows.
inline constexpr std::int32_t kModeFlyover = 0, kModeCountdown = 1, kModeStart = 2, kModeRacing = 3, kModeFinished = 4, kModeResults = 5, kModeAfter = 6;

struct RulesView {
  const RulesData& data;
  CheckpointWorld checkpoint;  // the course's ring, nodes, direction and the two gates
  float lapClockStep = 0;
  float timeStep = 0;
};

enum class RulesOutcome { Done, NoPlayerTables, TableOverrun };   // NoPlayerTables: a car that is a player of no table of the race (a player index of 2 or more, or 1 in a race of one)

// The game's draw (`draw()`, 0x211AA0: the value), a voice request (`requestSound(id)`, 0x2A0A50 with the game's volume and ramp), the clutches (`engageClutches()`,
// 0x2042F0), the byte 0x1E36811 that a new lap sets (`carsSoundTheirMarks()`: every car sounds its marks from then on, `CarSoundState::marksEverywhere`) and a player's car by its place in the race's list (`playerCar(i)`).
// `padWordOf(i)`: the pad word the player's slot names (0x2144C0 hands it to the car, race-flow.md 3); `setExitCode(code)`: the exit word 0x1DDF590 (race_end.h).
template <class C>
concept RulesCallees = requires(C& callees, std::int32_t id, std::int32_t index) {
  { callees.padWordOf(index) } -> std::same_as<std::uint16_t>;
  callees.setExitCode(id);
  { callees.draw() } -> std::same_as<std::uint32_t>;
  callees.requestSound(id);
  callees.startExtensionVoice();
  callees.engageClutches();
  callees.carsSoundTheirMarks();
  { callees.playerCar(index) } -> std::same_as<Car&>;
};

}  // namespace kamata::sim
