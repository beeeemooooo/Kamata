#include "car_effect_globals.h"

namespace kamata::v1 {

// The sound record of the car a0: both of the original's branches (a player's car, another) give the same address, the car's number times 0x90 from the table's start. The
// port has no function for it: the records are an array the car's number indexes (sim::EffectCar); this binds that address.
void thunk_29cd98(Call& call) {
  call.setResult(static_cast<std::int32_t>(globals::kSoundRecords + call.argument(0) * globals::kSoundRecordBytes));
}

}  // namespace kamata::v1
