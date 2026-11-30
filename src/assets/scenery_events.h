#pragma once
// The events that start the scenery objects (docs/behaviour/scenery-objects.md 1.4): the table of one course group, direction and kind (the race's or the replay's) as the executable holds it, a count and that
// many records of fifteen 16-bit words (`0x239740` reads them). A record is kept as the words say; what a type is and what a node means is the simulation's (`sim::SceneryEvent`, `sim::stepScenery`).
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kMaxSceneryEvents = 64;   // the game's active flags are 64 (`0x1D68F60`)
inline constexpr std::int16_t kSceneryTypes = 0x14;      // the types the game's code names are 0 to 0x13 (some of them have no start: sim/scenery_types.h)

struct SceneryEventRecord {
  std::int16_t courses = 0;                    // word 0: a nibble for each course (sub) of the group, the event exists on course `sub` when `(courses >> 4 sub) & 15` is not zero
  std::array<std::int16_t, 8> nodes{};         // words 1 to 8: four pairs, node ranges for a ranged event, the starting nodes by lap code for a timed one (in the even places)
  std::int16_t type = 0;                       // word 9
  std::int16_t animation = 0;                  // word 10: the pack entry of the animation's rotation track (the translation track is the next)
  std::array<std::int16_t, 3> lightNodes{};    // words 11 to 13: the node whose light lights the object, on course sub 0, 1, 2
  bool ranged = false;                         // word 14 not zero
};

// The events of course group `group`: for a race the table of the direction, for a replay or demo (`replayTable`) the other table of the same direction. `reverse` is the hub's direction
// word (+0x10) being not zero. Fails for a group the release lacks, a count above 64 or below zero, a type outside 0 to 0x13, and a table that runs out of the executable's file bytes.
core::Outcome<std::vector<SceneryEventRecord>> readSceneryEvents(const ExecutableImage& image, const ReleaseInfo& release, std::uint32_t group, bool reverse, bool replayTable);

}  // namespace kamata::assets
