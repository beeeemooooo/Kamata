#include "race_map.h"
#include "record_io.h"
#include "sim/race_mode_rules.h"
#include "sim/race_setup.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1 {

// The world record starts a race of mode a0 (sim::startWorldRecord). The hub and the world record are read through their map and the changed words
// stored; the two words that copy the mode (world +0x14 and +0x18) are not read by the tree and have no field, so the thunk stores them by their
// offsets, as the original does.
void thunk_213bc0(Call& call) {
  const sim::Race before = readRecord<sim::Race>(call, world::kCourse, kRaceMap);
  sim::Race race = before;
  sim::startWorldRecord(race, sim::checkedRaceMode(static_cast<std::int32_t>(call.argument(0))));
  writeChanges(call, world::kCourse, before, race, kRaceMap);
  constexpr std::uint32_t kModeCopies[] = {world::kWorld + 0x14, world::kWorld + 0x18};
  for (const std::uint32_t address : kModeCopies) call.writeU32(address, static_cast<std::uint32_t>(race.gameMode));
}

}  // namespace kamata::v1
