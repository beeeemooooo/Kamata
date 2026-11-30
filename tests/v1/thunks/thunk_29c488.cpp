#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarWind (car_body_voices.h): f12 the speed, a0 the car, a1 the pitch (-1: the group's), a2 the volume, a3 the offset word, t0 the pan.
void thunk_29c488(Call& call) {
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundCarWind(tables, globals::readCarEffectVoices(call, call.argument(0)), call.floatRegister(12), static_cast<std::int32_t>(call.argument(1)),
                    static_cast<std::int32_t>(call.argument(2)), static_cast<std::int32_t>(call.argument(3)), static_cast<std::int32_t>(call.argument(4)), globals::fromGp(call, 0x6D28),
                    call.readS8(sound_memory::kBusySignedByte) == 1, random, soundPanTable(call), globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
