#include "player_snapshot_io.h"
#include "step_globals.h"
#include "sim/player_snapshot_stage.h"

namespace kamata::v1 {

// sim::stepExcursionMark for the computer-driven car a0: a snapshot of the race's list entry a0 + the number of human players (the word at 0x01DBFD8C)
// into the player's record (0x01E36940 + 0x90 a0, player_sound_map.h), and the excursion mark of the computer's car (the pointer at 0x01DBFD20 + 4 a0):
// [0x4F] the car's strength byte when it is not zero, [0x49] the mark's kind, [0x4C] its amount, [0x4A] its extent. In the car: [0xD5C] the strength,
// [0xEB4] the excursion value, [0x3DA] a halfword that allows it. Globals: gp - 0x79AC the limit, gp - 0x79A8 the floor, gp - 0x79A4 the scale, and the
// snapshot's gp - 0x79C0. The original indexes past the lists for a player beyond them: the thunk traps.
void thunk_217420(Call& call) {
  PlayerSnapshotCalls calls(call, player_sound::recordOfComputer(call.argument(0)));
  if (!calls.ok()) return;
  const std::optional<sim::ExcursionRefs> refs = sim::excursionRefs(calls.race(), call.argument(0));
  if (!refs) {
    call.trap("the excursion mark asks for a car beyond the race's lists");
    return;
  }
  const sim::ExcursionMarkSetup setup = globals::excursionMarkSetup(call);
  sim::stepExcursionMark(calls.carAt(refs->listed), calls.carAt(refs->computer), calls.record(), setup);
  calls.flush();
}

}  // namespace kamata::v1
