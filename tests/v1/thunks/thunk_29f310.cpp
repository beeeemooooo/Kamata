#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::nearestCarDistance (race_sound_beds.h): the least distance of a car that sounds, from the game's constant at gp - 0x6D34; the float in f0.
void thunk_29f310(Call& call) {
  call.setFloatRegister(0, sim::nearestCarDistance(globals::readCars(call, 0, sim::kEngineCars), globals::fromGp(call, 0x6D34)));
}

}  // namespace kamata::v1
