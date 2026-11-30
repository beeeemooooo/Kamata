#include "image_compare.h"

#include <cstring>

namespace kamata::v1 {

ImageDiff compareImages(std::span<const std::uint8_t> ours, std::span<const std::uint8_t> theirs) {
  ImageDiff diff;
  const std::size_t size = ours.size() < theirs.size() ? ours.size() : theirs.size();
  constexpr std::size_t kBlock = 4096;
  bool open = false;
  for (std::size_t base = 0; base < size; base += kBlock) {
    const std::size_t block = size - base < kBlock ? size - base : kBlock;
    if (!open && std::memcmp(ours.data() + base, theirs.data() + base, block) == 0) continue;  // the common case
    for (std::size_t i = base; i < base + block; ++i) {
      if (ours[i] == theirs[i]) {
        open = false;
        continue;
      }
      ++diff.differing_bytes;
      if (!open) {
        open = true;
        ++diff.run_count;
        if (diff.runs.size() < ImageDiff::kMaxRuns) diff.runs.push_back({static_cast<std::uint32_t>(i), 0});
      }
      if (diff.run_count <= ImageDiff::kMaxRuns) ++diff.runs.back().length;
    }
  }
  return diff;
}

}  // namespace kamata::v1
