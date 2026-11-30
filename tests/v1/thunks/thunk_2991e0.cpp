#include "car_effect_globals.h"

namespace kamata::v1 {

// sim::firstFlaggedNode (course.h) on the sign bit of the course nodes' words: a0 and a1 the two nodes (put in order as 0x2990C8 does); the first node from a1 forwards to a0 whose
// word is negative, or -1.
void thunk_2991e0(Call& call) {
  call.setResult(sim::firstFlaggedNode(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)), globals::ringNodes(call), sim::kNodeMarkBit,
                                       globals::nodeWords(call)));
}

}  // namespace kamata::v1
