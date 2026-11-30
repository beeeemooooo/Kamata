#pragma once
// The two number tables of the race-side screens' helpers (K8 R6, docs/formats/MENU_ART.md 11), read at load from the user's executable (`MenuRaceRelease`): the scrolling text's glyph advances (`0x25B2F8`) and the
// ring's cosines (`0x25FFF0`). No picture: the helpers' cells are `MenuArt::raceSprites` and `MenuArt::raceSheet`.
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct MenuRaceTables {
  std::vector<std::int32_t> glyphAdvances;   // by the routine's glyph index: how far the next glyph starts, less the routine's own 3
  std::vector<std::int16_t> ringCosines;     // one a degree from 0, in 4.12 fixed point (4096 is one)
  float letterSqueeze = 0.0f;                // the flat glyph draw's y factor (0.92)
};

// Fails, saying which table, when the image does not hold it.
core::Outcome<MenuRaceTables> readMenuRaceTables(const ExecutableImage& image, const MenuRaceRelease& release);

}  // namespace kamata::assets
