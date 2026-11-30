#pragma once
// extentGap (0x204C28, sim/course.h) of two car-like records in guest memory: the floats at +0x58 and +0x78 of each; shared by the
// thunks of 0x204C28 and 0x204F90 (which calls it).
#include "sim/course.h"
#include "thunk.h"

namespace kamata::v1 {

inline float extentGapOf(Call& call, std::uint32_t first, std::uint32_t second, bool alternate) {
  return sim::extentGap(call.readFloat(first + 0x58), call.readFloat(first + 0x78), call.readFloat(second + 0x58), call.readFloat(second + 0x78),
                        alternate);
}

}  // namespace kamata::v1
