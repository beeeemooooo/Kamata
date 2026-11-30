#include "node_state_record.h"

namespace kamata::v1 {

// The two words about a node (node_state_record.h); the result is returned in v0.
void thunk_20df30(Call& call) {
  call.setResult(static_cast<std::int32_t>(
      nodeBits(call, static_cast<std::int64_t>(call.argument64(0)), static_cast<std::int32_t>(call.argument(1)), static_cast<std::int32_t>(call.argument(2)))));
}

}  // namespace kamata::v1
