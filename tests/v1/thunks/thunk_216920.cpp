#include "player_snapshot_io.h"
#include "sim/player_snapshot_stage.h"

namespace kamata::v1 {

// sim::stepCarSnapshot: the a1'th car of the race's list copied into the record at a0 (player_sound_map.h; the record of a player, the snapshot words of it).
// In the record: [3] the flag, [4] the level, [8] the 16-bit integer, [0x10] [0x20] [0x30] the vectors, [0x40] the speed, [0xA] and [0xC] the halfwords. In the
// car: [0xD04] the level, [0xD10] the scalar, [0x10] [0x20] [0xD0] the vectors, [0xCA8] the speed, [0x1BC] and [0x1C0] the halfwords. gp - 0x79C0 is the
// threshold. The record does not overlap the car or the race. The original indexes past the list for an index beyond it: the thunk traps.
void thunk_216920(Call& call) {
  PlayerSnapshotCalls calls(call, call.argument(0));
  if (!calls.ok()) return;
  const std::optional<std::uint32_t> ref = sim::snapshotRef(calls.race(), call.argument(1));
  if (!ref) {
    call.trap("the car snapshot asks for an entry beyond the race's list");
    return;
  }
  sim::stepCarSnapshot(calls.carAt(*ref), calls.record(), call.readFloat(call.globalPointer() - player_snapshot::kLevelThresholdFromGp));
  calls.flush();
}

}  // namespace kamata::v1
