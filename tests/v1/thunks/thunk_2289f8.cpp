#include "lazy_records.h"
#include "player_status_map.h"
#include "step_globals.h"
#include "sim/status_slot_stage.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::stepStatusSlots for each slot before the first with a negative index byte (up to 16; status_slot.h), then the original jumps into the fading of the
// voices (0x229168). A slot is the status record of the player (player_status_map.h): [0] the index of its ceiling in the table at 0x002F55F0, [1] the mode,
// [2] held, [3] rising, [4] pulsing (the catch-up flag), [8], [0xC], [0x18], [0x1C], [0x20] and [0x10] the six levels, [0x14] the counter, [0x24] the amount
// (all but [0] and the flags written). The records are read as the stage asks for them and stored before the jump.
void thunk_2289f8(Call& call) {
  AliasGuard guard(call);
  LazyRecords<sim::PlayerStatus, kPlayerStatusMap> records(call, guard);
  const auto statusAt = [&](std::uint32_t slot) -> sim::PlayerStatus& { return records.at(player_status::recordOf(slot)); };
  const auto ceilingOf = [&](std::int32_t index) { return call.readFloat(globals::kStatusCeilingTable + static_cast<std::uint32_t>(index) * 4); };
  (void)sim::stepStatusSlots(statusAt, ceilingOf, [&] {
    records.flush();
    call.tailCall(0x229168);
    return TailCalled{};
  });
}

}  // namespace kamata::v1
