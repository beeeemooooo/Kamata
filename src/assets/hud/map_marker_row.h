#pragma once
// Where the course map's car markers go (docs/behaviour/hud.md 9.4): one row of the executable's table for each map, read at load. The marker routine (`0x253568`) places a car at
// `row.dx + trunc(x / row.scale + corner)` across and `row.dy + trunc(-z / row.scale + corner)` down, in the 640 x 448 screen's pixels.
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct HudMapMarkerRow {
  std::int32_t dx = 0, dy = 0;   // the map's own offset of the marker's origin on the screen
  float scale = 1.0f;            // course units to a screen pixel
};

// The row of map `map` (the HUD's course group, the same number as the map file's). Fails, saying why, for a map the release's table has no row for or a table the executable cannot answer.
core::Outcome<HudMapMarkerRow> readHudMapMarkerRow(const ExecutableImage& image, const HudRelease& release, std::uint32_t map);

}  // namespace kamata::assets
