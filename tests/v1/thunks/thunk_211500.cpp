#include "car_io.h"
#include "engine_data_map.h"
#include "globals_fields.h"
#include "pad_globals.h"
#include "pad_map.h"
#include "pad_slot_record.h"
#include "sim/engine_stage.h"
#include "sim/pad_vibration_stage.h"
#include "world_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

namespace {

// Entry 0x211500, sim::stepCarOverRev on the car in a0 (the field map: car_map.h) and its engine data (engine_data_map.h). Globals: the game's mode
// word and the time step at gp - 0x590C.
void overRev(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData engine = readEngineData(call, call.argument(0), f.body());
  sim::stepCarOverRev(f.car(), engine, globals::gameWorld(call));
  f.flush();
}

// Entry 0x2115E0, sim::stepPadVibration for the car in a0 and its player in a1. The pad record is the player's (pad_map.h); the steering byte is
// the first byte of the pad word the pointer at 0x1DC0BC0 + 4 * player names (the autopilot points it at the car's own pad word, which the stage
// reads and never stores). Globals: the weights and the threshold (pad_globals.h), the silence word and the game's mode.
void padVibration(Call& call) {
  const std::uint32_t player = call.argument(1);
  CarInFlight f(call, call.argument(0));
  PadInFlight pad = padOf(call, player, call.argument(0));
  sim::stepPadVibration(pad.record(), f.car(), globals::padVibrationTuning(call), call.readS32(world::kMode), call.readU32(globals::kPadSilence),
                        [&] { return call.readS8(call.readU32(padSlotAddress(player))); });
  pad.flush();
}

}  // namespace

// One function, entered at 0x211500 or 0x2115E0 (the generated function switches on the entry address).
void thunk_211500(Call& call) {
  if (call.entry() == 0x2115E0) padVibration(call);
  else if (call.entry() == 0x211500) overRev(call);
  else call.trap("0x211500 entered at an address the thunk does not know");
}

}  // namespace kamata::v1
