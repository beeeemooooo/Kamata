#pragma once
// The main menu's silhouette as the layer draws it (`view::MenuSceneKind::Silhouette`; the viewer `0x2364F0`, docs/formats/MENU_FIGURE_PACK.md). The host poses and projects the figure (ui/cinematic/menu_figure.h)
// and lends the builder its triangles on the 640 x 448 screen and the motion's colour; the builder hands the triangles to the GPU (`MenuFigureDraw`, `render/menu_trail/menu_figure_pass.h`) and puts one quad in the
// motion's colour at the fade's alpha where the figure lies among the layer's draws.
//
// Why a picture: the game draws the parts into a buffer where the first write of a pixel wins (the parts' TEST_2 DATE with FBA_2 1: a pixel whose alpha bit a part has set is not written again, `0x236998`) and
// composites the buffer at one alpha (`0x23D038`). The 2D layer has no stencil or destination test, and alpha-blending the 15,000 triangles one by one would darken every overlap again. The pass draws them into a
// coverage picture (every write the same, so overlaps change nothing) and the layer's quad is the composite. [ours; the CPU cut of the union into non-overlapping slabs it replaces cost 7 ms a tick]
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::render::menu {

// The posed figure of a tick: triangles (x0, y0, x1, y1, x2, y2) on the 640 x 448 screen, and the motion's colour (red | green << 8 | blue << 16, bytes as the pixel shows them: the GS's FOGCOL).
struct MenuFigureShape {
  std::vector<std::array<float, 6>> triangles;
  std::uint32_t colour = 0;
};

// The composite's alpha for the request's fade (0 to 48: `0x23D038`'s argument): `fade * 3 / 256`. [measured, open: in W1's stock frames (k8-w1-frames; dump t-N shows the figure's frame N - 1015) the figure's
// colour against the grey under it gives 0.127, 0.306, 0.455 at t-1034 to t-1054 (fades 20 to 40, under the fade-in's fill) and 0.552 at the top (48), a line through 0 with slope about 1.5 / 128: Kamata's
// frames give 0.134, 0.313, 0.463 and 0.560, 0.007 to 0.008 above. The spec's interim `0.19 + fade / 128` is rejected: it gives 0.19 at fade 0, where a motion's cut must not show, and misses the ramp's points. Why 1.5 and not
// the quad's `fade / 128` is not read (the GS passes `0x23D038` and `0x23D918` around the parts)]
float figureAlpha(std::int32_t fade);

}  // namespace kamata::render::menu
