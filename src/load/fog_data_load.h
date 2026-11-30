#pragma once
// `sim::FogData` from the executable (docs/behaviour/draw-select.md 5): the row of the course key that 0x21EA38 maps it to, the row's two distance words and its keyframes of the
// one-player view. The map is code in the original, a jump table whose targets are stubs that return a constant; it is read here as that table and each stub is checked to be only
// that (`jr ra` with a constant or zero in `v0` in its delay slot), so a release whose table is anything else is refused by name rather than guessed. No file is read.
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "sim/draw_data.h"

namespace kamata::load {

// Fails, saying why, for a key past the jump table or one the original maps to no row (-1: no course has it), a stub that is not a constant return, a row or a word the executable's file does
// not hold, keyframes whose keys do not fall (after a sentinel above the first key) to one at or below 0 within a table of `kMaxFogKeyframes`.
core::Outcome<sim::FogData> loadFogData(const assets::ExecutableImage& image, const assets::FogRelease& release, std::uint32_t courseKey);

}  // namespace kamata::load
