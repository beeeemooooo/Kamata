#pragma once
// D2009, the VS menu's hand-off to the two-player race: `0x2B1058`, which the dispatcher `0x2B2088` runs when a state returns 2 (VS12). The game writes the hub's words (`0x1DBFCEC` to `0x1DBFD0C`, `0x1DC0048`)
// and the two players' blocks (`0x1DBFDA0`, 0x70 bytes a player) from the machine's block; here the same arithmetic is a pure function of the VS pool and the executable's car table, which the host calls when the
// menus answer with the two-player mode (`race_start::kMode` = 6) to build the race (docs/behaviour/menus/vs_entry.md).
#include <array>
#include <cstdint>

#include "core/outcome.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/ext/vs_machine.h"

namespace kamata::ui::menu::kit::ext::vs {

// One player's block of the hub (`0x1DBFDA0 + 0x70 * player`): what the loader and the race's set-up read.
struct PlayerChoice {
  std::uint32_t carClass = 0;      // +0x00: the car row's class halfword
  std::uint32_t carVariant = 0;    // +0x04: the variant halfword of the car's row, or of the next row when the player's variant byte (0x1E49856) is 2
  std::int32_t gearbox = 0;        // +0x08: byte 0x1E49857 (0 automatic, 1 manual)
  std::int32_t emblem = 0;         // +0x10: byte 0x1E49853
  std::int32_t paint = 0;          // +0x14: byte 0x1E49852
  std::int32_t ownColours = 0;     // +0x18: -1 when the car takes the player's team colours (a car below 0x12), else 0
  std::int32_t number = 0;         // +0x1C: byte 0x1E49850
  std::uint8_t car = 0;            // the car's row (byte 0x1E49854)
  std::array<std::array<std::uint32_t, 3>, 4> colours{};   // +0x30: the four colour lines of the player's chosen colour group (words of 0x1E49860 + 0x40 * group)
};

struct RaceChoice {
  std::uint32_t opponents = 0;     // 0x1DBFCEC: 0, or the computer cars' choice plus one when the rules are the car race's (byte 0x1E4983C is 1)
  std::uint32_t reverse = 0;       // 0x1DBFCF0: the course index / 7
  std::uint32_t course = 0;        // 0x1DBFCF8: the course index % 7
  std::uint32_t timeOfDay = 0;     // 0x1DBFCFC
  std::uint32_t rubberBand = 0;    // 0x1DC0048 (hub +0x368, `RaceConfig::rubberBandSwitch`): the second row's choice; the two-player race's set-up `0x213C18` does not clear it
  std::uint32_t laps = 0;          // 0x1DBFD0C
  bool carRace = false;            // byte 0x1E4983C is 1: the rules of the race with computer cars
  std::array<PlayerChoice, 2> players{};
};

// `0x2B1058`. `cars` is the executable's car table (`ExeTables::carRows`). Fails, saying which player and row, when a player's car (or the next row its variant byte reads) is past the table.
core::Outcome<RaceChoice> raceChoiceOf(const Pool& pool, const exe::CarRows& cars);

}  // namespace kamata::ui::menu::kit::ext::vs
