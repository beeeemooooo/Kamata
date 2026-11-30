#pragma once
// The specifications of the cars from the disc's entries (docs/formats/SPECIFICATIONS.md): which entry of the archive holds the class table of a
// race and a player's specification, and what the game's loader (`0x217678`, states 2, 6 and 7, and the installer `0x215D28`) makes of their bytes.
// A specification is made as the original has it after its set-up: the class table's tuning added, a handling record scaled.
#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "assets/executable_image.h"
#include "core/outcome.h"
#include "core/race_mode.h"
#include "sim/sim_data.h"

namespace kamata::load {

// The hub words that pick the class table (state 2 of the loader).
struct ClassTableChoice {
  core::RaceMode mode = core::RaceMode::GrandPrix;  // hub +0
  std::int32_t difficulty = 0;  // hub +8, the difficulty: the Grand Prix indexes the executable's table by it, the duel and Pac-Man add it to a base, the 99 Trial takes seven groups to it
  std::int32_t classWord = 0;  // hub +0xC: the Grand Prix takes seven groups to it; the two-player race and the demo only ask whether it is zero
  std::int32_t group = 0;      // hub +0x18: the course group
};

// The archive entry that holds the race's class table, or nothing for a mode that loads none. Fails when a table of the executable the choice indexes
// is not in the file, an index leaves it, or the number does not fit an entry number; whether the archive has the entry is for the caller's read to say.
core::Outcome<std::optional<std::uint32_t>> classTableEntry(const assets::ExecutableImage& image, const ClassTableChoice& choice);

// A player's choice of car (hub +0xC0 and +0xC4 of its menu record, 0x70 bytes a player).
struct PlayerChoice {
  std::int32_t carClass = 0;
  std::int32_t variant = 0;
};

// The archive entry of the player's specification (states 6 and 7: the table at 0x2F2838 by class, plus the variant).
core::Outcome<std::uint32_t> playerSpecEntry(const assets::ExecutableImage& image, const PlayerChoice& choice);

// A specification as `SimData` holds it: the record, the handling record and the engine data it points at.
struct Specification {
  sim::CarSpec spec{};
  sim::Handling handling{};
  sim::EngineData engine{};
};

// The class table's entry: its fifteen specifications, with the tuning of the installer (`0x215D28`: the mass and the twenty torque values of each
// record get the record's two tuning words added, the torque values held at zero) and the handling records scaled. Fails when the entry is not the size
// of the table or a record's gear count is not one of the engine data's gears.
core::Outcome<std::array<Specification, sim::kClassSpecCount>> loadClassSpecifications(std::span<const std::uint8_t> entry);

// A player's specification entry: the record is read as it lies in the disc's entry, the words past the entry's end are the zeros that fill its last
// sector (D51 for the words the car reads there). Fails when the entry is not the size of a specification or its gear count is not valid.
core::Outcome<Specification> loadPlayerSpecification(std::span<const std::uint8_t> entry);

// Puts a specification in slot `slot` of `SimData` (the classes first, then the players: `sim::kSpecCount` slots).
void placeSpecification(sim::SimData& data, std::size_t slot, const Specification& specification);

}  // namespace kamata::load
