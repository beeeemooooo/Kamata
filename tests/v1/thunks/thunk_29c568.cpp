#include "car_effect_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopCarWind (car_body_voices.h): the wind of the car a0.
void thunk_29c568(Call& call) {
  GuestSoundTables tables(call);
  sim::stopCarWind(tables, globals::readCarEffectVoices(call, call.argument(0)));
  tables.flush();
}

}  // namespace kamata::v1
