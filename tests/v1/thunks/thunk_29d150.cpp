#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarSurface (car_contact_voices.h): a0 the car. The voice start (0x2963F0) is called through the registry.
void thunk_29d150(Call& call) {
  const std::uint32_t car = call.argument(0);
  sim::CarEffectVoices voices = globals::readCarEffectVoices(call, car);
  const sim::SurfaceConstants k{globals::fromGp(call, 0x6DCC), globals::fromGp(call, 0x6DC8)};
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundCarSurface(tables, voices, globals::readEffectCar(call, car), k, globals::volumeCap(call), globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
  globals::writeCarEffectVoices(call, car, voices);
}

}  // namespace kamata::v1
