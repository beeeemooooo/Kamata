#pragma once
// What the race's rules read from the course and the menu and never write (docs/behaviour/rules.md, K3 S2): the zones of the course the first player's lap
// time is taken in, the time limits of its row, and the finish's voice limit. `SimData` holds it; the loader makes it from the course
// pack (zones, limits) and the executable (the table of the final lap's voices); the test's snapshot reader from the hub's pointers.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::sim {

inline constexpr std::size_t kRuleZones = 4;

// A zone of the course: a range of nodes `[first, second]`; the zero range (both zero, or equal) is none. Zones are numbered from one.
struct RuleZone {
  std::int32_t first = 0, second = 0;
};

struct RulesData {
  std::array<RuleZone, kRuleZones> zones{};            // section 3 of the course pack, the direction's half (hub +0x390 points at it)
  std::array<std::int32_t, kRuleZones> zoneLimits{};   // section 4: the row the class and the player's choice pick (`load::classRowNumber`; read as `0x215E58` points at it, past the half for class 9 and up), in the game's units (hub +0x394)
  // 0x214D30: the rank below which a finishing player is told "good" (the voice picks by it). The game reads it from a table of the data section indexed by two
  // menu words that are zero in both recordings; the loader uses the first entry (stand-in, ours).
  std::int32_t finishRankLimit = 0;
  // 0x2149E0: the checkpoint race's table of time extensions, in minutes (the bytes hub +0x384 names, `count` of them: 9 in the oval, 0x129 in the 99 Trial; 0x213C18 stores the
  // count at 0x1DC0068). Byte 0 is the race's own limit (setup); a section done takes the byte `Race::bonusIndex` names. Empty in a race that is not a checkpoint race.
  std::vector<std::uint8_t> timeExtensions;
};

}  // namespace kamata::sim
