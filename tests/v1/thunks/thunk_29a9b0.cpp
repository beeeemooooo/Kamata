#include "car_sound_globals.h"

namespace kamata::v1 {

// sim::engineRowParameter (engine_bank.h): a0 the car, a1 the number (0 to 7) of the row's words after its first two.
void thunk_29a9b0(Call& call) {
  const std::uint32_t car = call.argument(0), record = globals::kSoundRecords + car * globals::kSoundRecordBytes;
  call.setResult(sim::engineRowParameter(globals::engineRows(call), static_cast<std::int32_t>(car), call.readU8(record + 1), call.readU8(record + 2), static_cast<std::int32_t>(call.argument(1))));
}

}  // namespace kamata::v1
