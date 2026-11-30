#include "extent_gap_record.h"

namespace kamata::v1 {

// extentGap of the records at a0 (first) and a1 (second; extent_gap_record.h); a2, compared as 64 bits, is the `alternate` flag. The
// result is returned in f0.
void thunk_204c28(Call& call) {
  call.setFloatRegister(0, extentGapOf(call, call.argument(0), call.argument(1), call.argument64(2) != 0));
}

}  // namespace kamata::v1
