#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundPassingCar (passing_voices.h): a0 the car, a1 the listener. The answer in v0 is a leftover of the original's flow, not read by its callers. The pool's voices are
// a car's handle words (0x1D9C10C + 8 a place); the car of a place is the word before it, written back.
void thunk_29c700(Call& call) {
  const std::uint32_t car = call.argument(0), listener = call.argument(1);
  const sim::EffectCar record = globals::readEffectCar(call, car);
  const sim::EffectListener view = globals::readEffectListener(call, listener);
  std::array<sim::PassingVoice, sim::kPassingVoices> pool = globals::readPassingPool(call);
  const sim::PassingConstants k{globals::fromGp(call, 0x6E18), globals::fromGp(call, 0x6E14), globals::fromGp(call, 0x6E10), globals::fromGp(call, 0x6E0C)};
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundPassingCar(tables, pool, static_cast<std::int32_t>(car), record, view, call.readS8(globals::kModeByteAddress) == 0, k, globals::ringNodes(call), call.readS8(globals::kModeByteAddress) == 1,
                       random, soundPanTable(call), globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
  globals::writePassingPool(call, pool);
}

}  // namespace kamata::v1
