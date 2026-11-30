#pragma once
// The races the host can start and the words that make each (ours, K6 H1b, register D1120; the menus' race start and `--race --mode` read it): one entry for every configuration of the hub that the oracle's recordings hold (docs/research/k6-modes.md 7: the start blocks
// of `k6-gp`, `k6-oval`, `k6-duel`, `k6-battle`, `k6-ta`, `k6-free`, `k6-trial99`, `k6-pacman`, `k6-two`, `k6-two-cw`, and the direction and the time of day of `k6-reverse`, `k6-ta-reverse`, `k6-evening`, `k6-night`). An entry holds
// the words the mode's own screen of the game writes before the loader (the table of k6-modes.md 2): the mode, the class word or the opponent, the course group and the course within it, the cars. What the player chooses beside
// them (the direction, the time of day, the laps) is where the mode's screen lets the player choose it. A configuration no recording holds is not an entry (register D1121).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "core/race_mode.h"
#include "host/race_start.h"

namespace kamata::host {

struct RaceModeEntry {
  std::string_view slug;         // the command line's name of the mode (`--mode`)
  core::RaceMode mode;
  std::int32_t classWord;        // hub +0xC: the Grand Prix's class, the duel's opponent (4: Battle Royal), the two-player race's cars (0: none, 1: four computer cars)
  std::int32_t group;            // hub +0x18: the course group
  std::int32_t sub;              // hub +0x1C when the time of day is not the player's: the course within the group (1 the evening course, 2 the lit one)
  bool reverseAllowed;           // the mode's screen offers the reverse course (the Grand Prix's list, the time attack's and the free run's)
  bool timeOfDayAllowed;         // the course within the group is the player's choice
  std::int32_t minLaps, maxLaps; // equal: the laps are the mode's
  std::int32_t cars, computerCars, players;
  bool checkpointRace;           // hub +0x14: the oval and the 99 Trial
};

// Every race the host starts.
std::span<const RaceModeEntry> raceModes();

// The entry whose slug is `slug`.
std::optional<std::size_t> raceModeIndexOf(std::string_view slug);

// The start words of `entry` raced in the direction `reverse` at the time of day `timeOfDay` (0 day, 1 evening, 2 night) for `laps` laps. The direction, the time of day and the laps the mode does not leave to the player are the
// mode's own, whatever is asked; the laps are clamped to the mode's range.
RaceStart raceStartOfMode(const RaceModeEntry& entry, bool reverse, int timeOfDay, int laps);

// Where a race of an entry's mode is run when a screen of the game's menus chose it (playtest 3): the hub's class word (+0xC), course group (+0x18), course within the group (+0x1C), direction (+0x10) and laps,
// as the mode's runner wrote them. The entry gives the rest (the mode, the cars, the checkpoint word).
struct ModePlace {
  std::int32_t classWord = 0;
  std::int32_t group = 0;
  std::int32_t sub = 0;
  bool reverse = false;
  int laps = 0;
};

// The start words of `entry` at `place`, the words taken as they are (`raceStartOfMode` keeps to the mode's limits).
RaceStart raceStartOfModeAt(const RaceModeEntry& entry, const ModePlace& place);

}  // namespace kamata::host
