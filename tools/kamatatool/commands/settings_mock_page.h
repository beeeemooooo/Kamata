#pragma once
// The mock settings page of piece S0 (docs/status/settings/s0.md): the labels of docs/SETTINGS_PLAN.md 2.3 drawn with `ui/pc_settings` in the game's fonts, laid out like the game's Options page (measured from
// `kamata --menus --screen options_menu --shot`). It proves the drawing layer and the fonts; the real page is the overlay's (S3), which makes its own layout from the settings' rows.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "render/menu/menu_layer_art.h"
#include "ui/pc_settings/draw.h"

namespace kamata::tool {

// What the page reads of the game's art: the information line's glyphs, the fonts' advances (the layer art), the sprite ids of the hint strip's button glyphs (the executable's table at 0x316B00, row 0) and the
// colour table.
struct MockPageArt {
  const ui::pc_settings::InfoFont& info;
  const render::menu::MenuLayerArt& layerArt;
  const std::array<std::uint32_t, 9>& hintSprites;
  const std::vector<std::uint32_t>& colourTable;
};

// Appends the page's calls (chip coordinates, a 640 by 448 screen) to the canvas.
void drawMockSettingsPage(ui::pc_settings::Canvas& canvas, const MockPageArt& art);

}  // namespace kamata::tool
