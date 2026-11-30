#pragma once
// Makes the race HUD's art from the user's disc (docs/formats/HUD.md; D55: once, at load). The data it makes is `hud_art.h`; the renderer includes that and never this.
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/hud/hud_art.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

// The art of a kind that has a needle file: its panel files' pictures, the common file's race sheet and the race's map (the file of `map`, the race's group, 0 to `courseMapCount - 1`, and the marker row of the same number), each
// played into two image memories (filled with 0 and with 0xFF); a sprite gets the picture of the memory whose cell of it the files wrote (the same texels in both fills: a cell the
// files did not write reads as the fill). A sprite no memory holds written (a sprite of another kind) has no picture. Fails, saying why, for a kind with a tachometer file (not built
// yet), a map without a file or a marker row, and anything the files do not play or the executable does not hold.
core::Outcome<HudArt> buildHudArt(GameFiles& game, const ExecutableImage& image, std::int32_t kind, std::uint32_t map, std::uint32_t rankEntry);

}  // namespace kamata::assets
