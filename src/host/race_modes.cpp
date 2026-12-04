#include "host/race_modes.h"

#include <algorithm>
#include <array>

#include "host/default_race.h"
#include "sim/record_defaults.h"

namespace kamata::host {

namespace {

using core::RaceMode;

constexpr std::int32_t kFreeLaps = 9;   // a lap threshold is a plain number of the rules; the Grand Prix has offered 1 to 9 since K5

// The numbers are the recordings' start blocks (see the header); the laps of the oval and of the free run are the 3 the recordings hold (the oval's screen writes 3; the free run has no end by laps) and the
// 99 Trial's 99 is its mode's.
// The Grand Prix entries here are round 0 races (`--mode`), so their final-round word (`RaceConfig::rampWord`) is 0; the menus' rounds set it in menu_race_start.cpp.
constexpr std::array<RaceModeEntry, 10> kModes{{
    {.slug = "grand-prix", .mode = RaceMode::GrandPrix, .classWord = 0, .group = 2, .sub = 0, .reverseAllowed = true, .timeOfDayAllowed = true,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 14, .computerCars = 13, .players = 1, .checkpointRace = false},
    {.slug = "oval", .mode = RaceMode::GrandPrix, .classWord = 2, .group = 5, .sub = 1, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 3, .maxLaps = 3, .cars = 14, .computerCars = 13, .players = 1, .checkpointRace = true},
    {.slug = "duel", .mode = RaceMode::Duel, .classWord = 0, .group = 4, .sub = 0, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 2, .computerCars = 1, .players = 1, .checkpointRace = false},
    {.slug = "battle-royal", .mode = RaceMode::Duel, .classWord = 4, .group = 3, .sub = 1, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 5, .computerCars = 4, .players = 1, .checkpointRace = false},
    {.slug = "time-attack", .mode = RaceMode::TimeAttack, .classWord = 0, .group = 2, .sub = 0, .reverseAllowed = true, .timeOfDayAllowed = true,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 1, .computerCars = 0, .players = 1, .checkpointRace = false},
    {.slug = "free-run", .mode = RaceMode::FreeRun, .classWord = 0, .group = 2, .sub = 0, .reverseAllowed = true, .timeOfDayAllowed = true,
     .minLaps = 3, .maxLaps = 3, .cars = 1, .computerCars = 0, .players = 1, .checkpointRace = false},
    {.slug = "trial-99", .mode = RaceMode::NinetyNineTrial, .classWord = 4, .group = 0, .sub = 0, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 99, .maxLaps = 99, .cars = 14, .computerCars = 13, .players = 1, .checkpointRace = true},
    {.slug = "pac-man", .mode = RaceMode::PacMan, .classWord = 4, .group = 2, .sub = 0, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 5, .computerCars = 4, .players = 1, .checkpointRace = false},
    {.slug = "two-players", .mode = RaceMode::TwoPlayers, .classWord = 0, .group = 2, .sub = 0, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 2, .computerCars = 0, .players = 2, .checkpointRace = false},
    {.slug = "two-players-cars", .mode = RaceMode::TwoPlayers, .classWord = 1, .group = 2, .sub = 0, .reverseAllowed = false, .timeOfDayAllowed = false,
     .minLaps = 1, .maxLaps = kFreeLaps, .cars = 6, .computerCars = 4, .players = 2, .checkpointRace = false},
}};

// The record a configuration starts from when `sim::recordStartOf` has no entry for it (a mode and course group or direction the oracle's recordings do not hold; of the entries above, the reverse free run): the
// best lap 0 and no section times, as before the K6 H1b table (register D1100). Not the game's value (with no card it is the executable's default table, not read for these modes): named so a reader sees the choice.
constexpr sim::RecordStart kUnrecordedStart{};

}  // namespace

std::span<const RaceModeEntry> raceModes() { return kModes; }

std::optional<std::size_t> raceModeIndexOf(std::string_view slug) {
  const auto at = std::find_if(kModes.begin(), kModes.end(), [&](const RaceModeEntry& e) { return e.slug == slug; });
  if (at == kModes.end()) return std::nullopt;
  return static_cast<std::size_t>(at - kModes.begin());
}

RaceStart raceStartOfMode(const RaceModeEntry& entry, bool reverse, int timeOfDay, int laps) {
  return raceStartOfModeAt(entry, {.classWord = entry.classWord, .group = entry.group, .sub = entry.timeOfDayAllowed ? std::clamp(timeOfDay, 0, 2) : entry.sub,
                                   .reverse = entry.reverseAllowed && reverse, .laps = std::clamp<std::int32_t>(laps, entry.minLaps, entry.maxLaps)});
}

RaceStart raceStartOfModeAt(const RaceModeEntry& entry, const ModePlace& place) {
  RaceStart start = entry.mode == RaceMode::TwoPlayers ? twoPlayerRaceStart() : defaultRaceStart();   // the cars' paint, the seed, the generator, the frame word
  const bool backwards = place.reverse;
  const std::int32_t sub = place.sub;
  const std::int32_t lapCount = place.laps;

  load::RaceSelection& s = start.selection;
  s.mode = entry.mode;
  s.classWord = place.classWord;
  s.reverse = backwards;
  s.group = place.group;
  s.courseSub = sub;
  s.carCount = entry.cars;
  s.playerCount = entry.players;
  s.computerCars = entry.computerCars;

  sim::RaceConfig& c = start.config;
  c.mode = entry.mode;
  c.classWord = place.classWord;
  c.reverse = backwards ? 1 : 0;
  c.surfaceWord = static_cast<std::uint32_t>(place.group);
  c.courseSub = sub;
  c.lapThreshold = lapCount;
  c.carCount = entry.cars;
  c.checkpointRace = entry.checkpointRace ? 1 : 0;
  const std::optional<sim::RecordStart> records = sim::recordStartOf(entry.mode, c.surfaceWord, backwards, s.menuClass, s.menuRound);
  const sim::RecordStart record = records.value_or(kUnrecordedStart);
  c.bestLap = record.bestLap;
  c.bestSections = record.sections;
  return start;
}

}  // namespace kamata::host
