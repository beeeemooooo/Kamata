#include "thunk.h"

namespace kamata::v1 {

// Stores a1 in the word at +0x80 of the record that the a0'th pointer of the table at gp - 0x5650 points at. A plain store with no logic,
// so there is no kernel.
void thunk_255e68(Call& call) {
  const std::uint32_t table = call.globalPointer() - 0x5650 + (call.argument(0) << 2);
  call.writeU32(call.readU32(table) + 0x80, call.argument(1));
}

}  // namespace kamata::v1
