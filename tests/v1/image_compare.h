#pragma once
// Byte comparison of two images of the same size (RAM or scratchpad), reported as runs, for the V1 lockstep test.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace kamata::v1 {

struct DiffRun {
  std::uint32_t offset = 0;
  std::uint32_t length = 0;
};

struct ImageDiff {
  std::size_t differing_bytes = 0;
  std::vector<DiffRun> runs;  // maximal runs of differing bytes, in address order; at most kMaxRuns kept (more than that is not a real comparison and is reported as such)
  std::size_t run_count = 0;  // all of them, including those not kept

  static constexpr std::size_t kMaxRuns = 1u << 20;  // every run of a 32 MiB image that differs everywhere is kept
};

// `ours` and `theirs` must have the same size.
ImageDiff compareImages(std::span<const std::uint8_t> ours, std::span<const std::uint8_t> theirs);

}  // namespace kamata::v1
