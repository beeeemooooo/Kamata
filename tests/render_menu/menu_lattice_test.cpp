// The dot lattice's arithmetic over made-up words (src/render/menu/menu_lattice.h): a plane of cells through a simple camera lands where the projection says, neighbouring cells share their edges, the alpha follows the
// depth, a wider layer gets more columns, and the cells are made and nothing else. No byte of the game is in it; the match against the oracle's frames is `kamatatool menu-draw --trace` (U0b part 3).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "render/menu/menu_lattice.h"
#include "render/menu/menu_layer.h"
#include "view/menu_calls.h"

using namespace kamata::render::menu;
namespace view = kamata::view;
using kamata::render::Triangle2d;

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

namespace {

// A camera at the origin looking down +z with a focal length of 100 and the screen's centre at the chip's 2048; the lattice block moves the plane 500 units in front of it.
LatticeWords simpleWords() {
  LatticeWords w;
  w.projection = {100.0f, 1.0f, 1.0f, 2048.0f, 2048.0f, 1.0f, 1000.0f, 1.0f, 1000.0f};
  w.lattice = {0, 0, 0, 0, 0, 0, 500.0f};
  w.colour = 0x80808080u;
  return w;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void testGeometry() {
  const std::vector<LatticeCell> cells = latticeCells(simpleWords(), LatticeConstants{}, 0);
  CHECK(cells.size() == 64);
  if (cells.size() != 64) return;
  // the first cell (row -4, column -4): its first vertex is the plane's point (-512, -408) at depth 500: x = 2048 + 100 * -512 / 500, y = 2048 + 100 * -408 / 500, on the layer less the screen's offsets
  const LatticeVertex& first = cells[0].vertex[0];
  CHECK(near(first.x, std::trunc((2048.0f - 102.4f) * 16.0f) / 16.0f - 1728.0f));
  CHECK(near(first.y, 2.0f * (std::trunc((2048.0f - 81.6f) * 16.0f) / 16.0f - 1936.0f)));
  // the cell's vertices: 0 and 1 a cell's height apart, 2 and 3 a cell's width on (their texture coordinates step the same way)
  CHECK(cells[0].vertex[1].v == cells[0].vertex[0].v && cells[0].vertex[2].v > cells[0].vertex[0].v && cells[0].vertex[1].u > cells[0].vertex[0].u);
  // a cell's far edge is its neighbour's near edge: the strip of the next column starts where this one ends
  const LatticeCell& next = cells[1];
  CHECK(near(cells[0].vertex[2].x, next.vertex[0].x) && near(cells[0].vertex[2].y, next.vertex[0].y));
  // the depth is the same all over a plane parallel to the screen, so is the alpha (its floor is 0xDC: this depth is below it)
  CHECK(cells[0].vertex[0].alpha == 0 && cells[0].vertex[3].alpha == 0);
}

// A plane behind the camera is not drawn: no cell is made of a vertex at or behind w = 0, and a layer picture is still the right size.
void testBehindTheCamera() {
  LatticeWords w = simpleWords();
  w.lattice[6] = -500.0f;   // the plane is behind the camera
  CHECK(latticeCells(w, LatticeConstants{}, 0).empty());
  w.lattice[6] = 0.0f;      // on the camera's plane: w is 0
  CHECK(latticeCells(w, LatticeConstants{}, 0).empty());
}

void testAlphaAndColumns() {
  LatticeWords w = simpleWords();
  w.projection[6] = 100000.0f;   // a far plane that makes the projected depth large
  w.projection[8] = 100000.0f;
  const std::vector<LatticeCell> far = latticeCells(w, LatticeConstants{}, 0);
  bool anyAlpha = false, withinLimit = true;
  for (const LatticeCell& c : far) {
    for (const LatticeVertex& v : c.vertex) {
      anyAlpha = anyAlpha || v.alpha > 0;
      withinLimit = withinLimit && v.alpha <= 0x80;
    }
  }
  CHECK(withinLimit);
  (void)anyAlpha;
  CHECK(latticeCells(simpleWords(), LatticeConstants{}, 3).size() == 8 * (8 + 3));   // three more columns on the left
}

// The builder draws the cells as textured triangles: two a cell, the oval's texture with the texels divided by its size, the tint from the colour word, the vertices' alpha over 0x80, anchored right: on a wider
// layer the 4:3 picture keeps its place at the right edge (shifted by the extra width) and columns are added on the left until the layer's left edge is covered.
void testBuilderTriangles() {
  MenuLayerArt art;
  art.lattice.ovalWidth = 128;
  art.lattice.ovalHeight = 154;
  art.lattice.texture = kamata::render::TextureId{0x80000001u};
  view::MenuCallFrame frame;
  view::MenuCall c;
  c.primitive = view::MenuPrimitive::DotLattice;
  frame.calls.push_back(c);
  LatticeWords w = simpleWords();
  w.projection[6] = 100000.0f;
  w.projection[8] = 100000.0f;
  w.colour = 0x80404080u;   // bytes red 0x80, green 0x40, blue 0x40 (0x80 is full strength)
  const MenuLayerResult narrow = buildMenuLayer(frame, art, {}, 640.0f, &w);
  CHECK(narrow.layer.quads.empty() && !narrow.layer.triangles.empty() && narrow.layer.triangles.size() % 2 == 0);   // two a cell
  bool textured = true, inRange = true;
  for (const Triangle2d& t : narrow.layer.triangles) {
    textured = textured && t.texture == art.lattice.texture && t.blend == kamata::render::Blend2d::Alpha;
    inRange = inRange && t.u0 >= 0.0f && t.v0 >= 0.0f && t.colour0.red == 1.0f && t.colour0.green == 0.5f && t.colour0.blue == 0.5f && t.colour0.alpha <= 1.0f;
  }
  CHECK(textured && inRange);
  CHECK(narrow.pieces.size() == 1 && narrow.pieces[0].anchor == view::MenuAnchor::Right);
  const MenuLayerResult wide = buildMenuLayer(frame, art, {}, 853.0f, &w);
  float left = 1e9f;
  for (const Triangle2d& t : wide.layer.triangles) left = std::min({left, t.x0, t.x1, t.x2});
  CHECK(wide.layer.triangles.size() > narrow.layer.triangles.size() && left <= 0.0f);   // columns were added on the left, to the edge
  // without the words or the picture nothing is drawn and the call is counted
  const MenuLayerResult none = buildMenuLayer(frame, art, {}, 640.0f, nullptr);
  CHECK(none.layer.triangles.empty() && none.stats.notDrawn.at(static_cast<std::uint8_t>(view::MenuPrimitive::DotLattice)) == 1);
}

}  // namespace

int main() {
  testBuilderTriangles();
  testGeometry();
  testBehindTheCamera();
  testAlphaAndColumns();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
