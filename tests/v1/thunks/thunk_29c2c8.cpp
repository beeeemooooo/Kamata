#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarBody (car_body_voices.h): f12 the speed, a0 the car, a1 the pitch, a2 the volume, a3 the offset word, t0 the pan. The car's model and class bytes (its sound
// record's +1 and +2) pick the rows of its eight voices' groups.
void thunk_29c2c8(Call& call) {
  const std::uint32_t car = call.argument(0), record = globals::kSoundRecords + car * globals::kSoundRecordBytes;
  const sim::CarEffectVoices voices = globals::readCarEffectVoices(call, car);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundCarBody(tables, voices, globals::engineRows(call), call.readU8(record + 1), call.readU8(record + 2), static_cast<std::int32_t>(car), call.floatRegister(12),
                    static_cast<std::int32_t>(call.argument(1)), static_cast<std::int32_t>(call.argument(2)), static_cast<std::int32_t>(call.argument(3)),
                    static_cast<std::int32_t>(call.argument(4)), globals::effectVolume(call), globals::volumeCap(call), call.readS8(sound_memory::kBusySignedByte) == 1, random, soundPanTable(call),
                    globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
