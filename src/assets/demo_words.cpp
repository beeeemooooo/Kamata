#include "assets/demo_words.h"

namespace kamata::assets {

core::Outcome<std::array<std::int32_t, kDemoRampWords>> readDemoRamps(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<std::array<std::int32_t, kDemoRampWords>>;
  if (release.demo.rampGroups * 3 != kDemoRampWords) return Result::failure("the demo selector's table is not 8 groups of 3 words");
  ImageReader reader(image);
  std::array<std::int32_t, kDemoRampWords> words{};
  for (std::uint32_t i = 0; i < kDemoRampWords; ++i) words[i] = reader.s32(release.demo.rampTable + 4 * i);
  if (!reader.status().ok()) return Result::failure("the demo selector's table: " + reader.status().error);
  return Result::success(words);
}

}  // namespace kamata::assets
