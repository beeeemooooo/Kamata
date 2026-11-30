#include "car_sound_globals.h"

namespace kamata::v1 {

// sim::engineNumber (engine_bank.h): a0 the car; the model and class bytes are those of the car's sound record (+1 and +2 of 0x1E36820 + 0x90 a car), the row's number is the first
// word of the row of the players' table (0x311270) for a car below 2 and of the others' (0x311978).
void thunk_29aa58(Call& call) {
  const std::uint32_t car = call.argument(0), record = globals::kSoundRecords + car * globals::kSoundRecordBytes;
  call.setResult(sim::engineNumber(globals::engineRows(call), static_cast<std::int32_t>(car), call.readU8(record + 1), call.readU8(record + 2)));
}

}  // namespace kamata::v1
