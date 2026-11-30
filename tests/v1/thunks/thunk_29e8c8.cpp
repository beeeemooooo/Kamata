#include "car_loop_world.h"

namespace kamata::v1 {

// sim::soundFirstCars (car_sound_loops.h): a0 the view (0 or 1). The cars, listeners, effect voices and engines are read as values; the hearing, the engine and the effects are called through the
// registry with the original's registers (globals::LoopCalls). The cone is the game's at gp - 0x6E04 on, the ring's size the word at gp - 0x592C.
void thunk_29e8c8(Call& call) {
  globals::CarSoundValues values;
  globals::readCarSoundValues(call, values);
  GuestSoundTables tables(call);
  globals::LoopCalls calls(call, tables, values);
  sim::CarSoundWorld world{values.cars, values.listeners, values.effects, values.engines, {call.readS8(globals::kModeByteAddress), call.readU8(globals::kRequestsOffByte) != 0},
                           globals::coneConstants(call), globals::ringNodes(call)};
  sim::soundFirstCars(tables, calls, world, static_cast<std::int32_t>(call.argument(0)));
  tables.flush();
  globals::writeCarSoundValues(call, values);
}

}  // namespace kamata::v1
