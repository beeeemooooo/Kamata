#pragma once
// The words of the executable's data section the title screen reads (docs/behaviour/title-screen.md 3), as the release row `TitleRelease` names them: the sprite table of `0x2494C8` and the counter values at
// which its sprites come in. Read once at load from the user's executable; never stored in the program. The host hands them to `ui::TitleScreen` (the ui layer does not include this one).
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kTitleSpriteCount = 4;

struct TitleWords {
  std::array<std::uint64_t, 3 * kTitleSpriteCount> spriteTable{};
  std::array<std::int16_t, kTitleSpriteCount> spriteDelay{};
};

// Refuses a word the image does not hold and a delay that is negative or does not grow from one sprite to the next (the title brings its sprites in one after another).
core::Outcome<TitleWords> readTitleWords(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
