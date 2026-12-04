#pragma once
// A picture of the deterministic run's offscreen target as a file: `--shot` writes the last picture of a tick, `--shot-range` the last picture of every tick of a range (shot_range_sink.h). One readback, one PNG, one pixel hash.
#include <cstdint>
#include <string>

#include "core/outcome.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

// Where a series of pictures goes and how big they are: the stem of their names (`host/picture_series.h`) and their size.
struct PictureSeries {
  std::string out;
  std::uint32_t width = 0, height = 0;
};

// Reads `target` back (it holds the last picture drawn, after everything submitted so far has finished) and writes it as a PNG of `width` x `height` at `path`. Returns the pixel hash (`core::fnv1a64` over the RGBA8 bytes), which two runs on
// the same adapter and driver make equal. Fails, naming the path, when the file cannot be written; throws `rhi::Error` for a device failure (the run's guard reports it).
core::Outcome<std::uint64_t> writePicture(rhi::Device& device, rhi::Texture& target, std::uint32_t width, std::uint32_t height, const std::string& path);

}  // namespace kamata::host::live
