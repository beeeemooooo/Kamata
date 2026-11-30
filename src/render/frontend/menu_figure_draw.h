#pragma once
// The main menu's silhouette for one build, as the menus' figure pass draws it (K8, `render/menu_trail/menu_figure_pass.h`; the viewer `0x2364F0`): the posed figure's triangles on the game's 640 x 448 screen.
// The game draws the parts flat, in one colour, into a buffer where the first write of a pixel wins, and composites the buffer at a fade alpha; the pass draws the triangles into a coverage picture the layer's
// quad then composites in the motion's colour at the fade's alpha (the builder's `Silhouette`). Plain data, made by the menus' layer builder; no graphics API.
#include <array>
#include <cstddef>
#include <vector>

namespace kamata::render {

// `triangles` are (x0, y0, x1, y1, x2, y2) before the piece is anchored; `offsetX` is added to every x (the layer's margin: the 640-wide screen sits in the middle of a wider layer) and `width` is the
// picture's width on the game's scale, the layer's. Empty `triangles`: nothing to draw.
struct MenuFigureDraw {
  std::vector<std::array<float, 6>> triangles;
  float width = 640.0f;
  float offsetX = 0.0f;
};

// The most triangles a build may bring (the pass's buffers are sized by it; a figure over it is not drawn, and counted). The posed figure is about 15,000.
inline constexpr std::size_t kMaxMenuFigureTriangles = 32768;   // 786 KB of corners a frame slot

}  // namespace kamata::render
