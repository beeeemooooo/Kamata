#pragma once
// The demo selector's table of the executable (docs/behaviour/demo-selector.md 2): the word `0x218E68` copies to the sound ramp for the (group, sub) it picks. Read once at load from the user's executable.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kDemoRampWords = 24;   // 8 groups of 3

// Refuses a table the image does not hold or whose number of groups is not the one the selector reads.
core::Outcome<std::array<std::int32_t, kDemoRampWords>> readDemoRamps(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
