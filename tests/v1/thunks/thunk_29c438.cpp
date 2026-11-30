#include "car_effect_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopCarBodyVoices (car_body_voices.h): the eight own voices of the car a0.
void thunk_29c438(Call& call) {
  GuestSoundTables tables(call);
  sim::stopCarBodyVoices(tables, globals::readCarEffectVoices(call, call.argument(0)));
  tables.flush();
}

}  // namespace kamata::v1
