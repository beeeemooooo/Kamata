#include "random_record.h"

namespace kamata::v1 {

// nextRandom on the second state of the game, at gp - 0x5BE8 (the first is 0x211AA0's); the 16-bit value is returned in v0.
void thunk_211ae0(Call& call) {
  const std::uint32_t address = call.globalPointer() - random_memory::kSecondState;
  const sim::RandomStep step = sim::nextRandom(call.readU32(address));
  call.writeU32(address, step.state);
  call.setResult(static_cast<std::int32_t>(step.value));
}

}  // namespace kamata::v1
