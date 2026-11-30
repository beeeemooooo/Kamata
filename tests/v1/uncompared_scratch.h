#pragma once
// The part of the original's work record (the scratchpad, 0x70000000) that the V1 lockstep of the thunk-bound tree does not compare at the exit of the root:
// the first `world::kWorkRecordBytes` bytes, which every car's update clears and which the census shows nothing reads across a stage, a contact call, an update
// or a tick (docs/behaviour/scratch-census.md). At the exit those bytes hold what the last writers left (the contact's calls, then whatever the last update's
// stages left), which no function of the port keeps, so they are taken from the oracle's exit state before the comparison. What each kernel puts in them is
// checked where it is made: by the kernel's V0 case, which compares the words of its own record (the cases of the kernels that still write theirs), and
// through the cars' and the race's words, which are compared whole. The V0 cases of the functions that no longer write the record (register row D33) mask
// the same range at the window's work record. Test tool.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "thunks/world_globals.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kUncomparedScratchBytes = world::kWorkRecordBytes;

// Sets `ours` equal to `theirs` over the uncompared range; false when either image is shorter than the range (the caller stops: that is not a comparison).
[[nodiscard]] inline bool adoptUncomparedWords(std::span<std::uint8_t> ours, std::span<const std::uint8_t> theirs) {
  if (ours.size() < kUncomparedScratchBytes || theirs.size() < kUncomparedScratchBytes) return false;
  std::memcpy(ours.data(), theirs.data(), kUncomparedScratchBytes);
  return true;
}

}  // namespace kamata::v1
