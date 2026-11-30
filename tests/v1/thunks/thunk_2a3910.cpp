#include "thunk.h"

namespace kamata::v1 {

// A quadword copy (lq, sq): a0 = destination, a1 = source.
void thunk_2a3910(Call& call) { call.copyQuad(call.argument(0), call.argument(1)); }

}  // namespace kamata::v1
