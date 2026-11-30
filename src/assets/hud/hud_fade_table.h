#pragma once
// The fade's table (docs/formats/HUD.md 6): 20 words, the shape of every fade-in and fade-out of the HUD's signs and the message line (`0x2583F0`), read from the executable at load.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

constexpr std::uint32_t kFadeSteps = 20;
constexpr std::int32_t kFadeFull = 200;   // the table's last word: a full-strength step (the original divides by this, `0x2583F0`)

using HudFadeTable = std::array<std::int32_t, kFadeSteps>;

// Fails, saying why, for a table the executable cannot answer or one whose last word is not `kFadeFull` (the curve's end is read as it).
core::Outcome<HudFadeTable> readHudFadeTable(const ExecutableImage& image, const HudRelease& release);

}  // namespace kamata::assets
