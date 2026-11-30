#pragma once
// The panel behind a sign (`0x25B1B0`, docs/behaviour/hud.md 9.8): a sprite of its own, a row of the executable's table at `0x309A18` (24 bytes: the picture's texture register, the
// sprite's offset, the cell's corner and size). Read at load; the picture is the common file's section `commonSignPanelSection` played into image memory (`0x25B1B0` sends the
// sixth of the file's packets, `0x1E30AE8[5]`, then draws the row).
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct HudSignPanelRow {
  std::uint64_t texture = 0;     // the picture's texture register
  std::int16_t x = 0, y = 0;     // the sprite's offset on the 640 x 448 screen
  std::int16_t u = 0, v = 0;     // the cell's corner in the picture
  std::int16_t width = 0, height = 0;
};

// The row `release.signPanelRow` of the table. Fails, saying why, for a table the executable cannot answer or a row with no size.
core::Outcome<HudSignPanelRow> readHudSignPanelRow(const ExecutableImage& image, const HudRelease& release);

}  // namespace kamata::assets
