#include "random_record.h"

namespace kamata::v1 {

// nextRandom on the game's state at gp - 0x5BEC (random_record.h); the 16-bit value is returned in v0.
void thunk_211aa0(Call& call) {
  const std::uint32_t address = call.globalPointer() - random_memory::kFirstState;
  const sim::RandomStep step = sim::nextRandom(call.readU32(address));
  call.writeU32(address, step.state);
  call.setResult(static_cast<std::int32_t>(step.value));
}

}  // namespace kamata::v1
