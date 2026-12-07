#pragma once
// What the HUD's mesh drawing shares (`0x2589B8`, formats/HUD.md 5 and 6): the tachometer's pointer, the message line's glyphs and the start countdown's all place a mesh of strips the same
// way, so the units and the strips' conversion to triangles live here. Pure, plain float.
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "assets/hud/hud_message.h"
#include "assets/hud/hud_mesh.h"
#include "render/frontend/layer2d.h"

namespace kamata::render::hud {

constexpr float kSixteenths = 16.0f;       // the meshes' units per pixel at scale 1
constexpr float kVerticalFactor = 0.92f;   // the original squeezes a mesh's y before it turns it (0x333414)
// The mesh text's cursor moves, after a glyph, by the sum of the two characters' advances and this constant, times the scale and this unit (`0x259420`'s immediates 180.0 and 0.03125).
constexpr float kAdvanceConstant = 180.0f, kAdvanceUnit = 0.03125f;

struct Point {
  float x = 0.0f, y = 0.0f;
};

// The glyph of a character in the mesh font's tables: the character less the space (0 is the space, which draws nothing and only advances).
inline std::size_t meshIndex(char character) { return static_cast<std::size_t>(static_cast<unsigned char>(character) - 0x20); }

// Where the cursor moves after the glyph of `character` when `next` follows (`0x259420`): both advances and the constant, times the scale and the unit.
inline float nextCursor(const assets::HudMeshFont& font, char character, char next, float scale) {
  return (font.advance[meshIndex(character)] + font.advance[meshIndex(next)] + kAdvanceConstant) * scale * kAdvanceUnit;
}

// What is wrong with the characters of a mesh text call, empty when nothing: the mesh font has an advance for the characters 0x20 to 0x7E only.
inline std::string meshTextError(const std::string& text, const char* call) {
  for (const char character : text)
    if (character < 0x20 || character > 0x7E) return std::string("a ") + call + " call holds the character " + std::to_string(static_cast<int>(character)) + ", which the mesh font has no advance for";
  return {};
}

// A mesh as triangles: each strip a run of triangles over three consecutive vertices, every vertex placed by `place` and given the colour `colourOf` names for it.
template <class Place, class ColourOf>
void appendStrips(Layer2d& layer, const assets::HudMesh& mesh, Place&& place, ColourOf&& colourOf) {
  for (const assets::HudMeshStrip& strip : mesh) {
    const std::vector<assets::HudMeshVertex>& v = strip.vertices;
    for (std::size_t i = 0; i + 2 < v.size(); ++i) {
      const Point p0 = place(v[i]), p1 = place(v[i + 1]), p2 = place(v[i + 2]);
      Triangle2d triangle;
      triangle.x0 = p0.x; triangle.y0 = p0.y; triangle.x1 = p1.x; triangle.y1 = p1.y; triangle.x2 = p2.x; triangle.y2 = p2.y;
      triangle.colour0 = colourOf(v[i]);
      triangle.colour1 = colourOf(v[i + 1]);
      triangle.colour2 = colourOf(v[i + 2]);
      triangle.blend = Blend2d::Alpha;
      layer.triangles.push_back(triangle);
    }
  }
}

// The graphics chip's edge anti-aliasing (AA1: the pointer's draw sets it, the stream's PRIM has bit 7) as the oracle's renderer draws it: every triangle's edge is extended one native pixel outward
// (vertically for an edge that runs mostly across, else horizontally), the coverage falling from one at the edge to zero at the extension, and with alpha blending the coverage is the alpha.
// A native pixel is a column and a field row, two rows of the 448-row frame; "mostly across" is judged in the native pixels (a row counts half). The corners where two extensions differ are not
// capped (a few pixels at the tip). Applied to the triangles from `firstTriangle` on; a triangle with no area (a strip's padding) has no edge to extend.
inline void appendEdgeFringes(Layer2d& layer, std::size_t firstTriangle) {
  constexpr float kNativeRows = 2.0f;   // rows of the frame in a native pixel
  const std::size_t end = layer.triangles.size();
  for (std::size_t t = firstTriangle; t < end; ++t) {
    const Triangle2d tri = layer.triangles[t];
    const float x[3] = {tri.x0, tri.x1, tri.x2}, y[3] = {tri.y0, tri.y1, tri.y2};
    const Rgba colour[3] = {tri.colour0, tri.colour1, tri.colour2};
    const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (area == 0.0f) continue;
    for (int a = 0; a < 3; ++a) {
      const int b = (a + 1) % 3, c = (a + 2) % 3;
      const float dx = x[b] - x[a], dy = y[b] - y[a];
      const bool acrossMost = std::fabs(dx) >= std::fabs(dy) / kNativeRows;
      // The edge's normal (-dy, dx) points to the third corner's side when `side` is positive; the extension goes the other way.
      const float side = (-dy) * (x[c] - x[a]) + dx * (y[c] - y[a]);
      const float outwardX = side > 0.0f ? dy : -dy, outwardY = side > 0.0f ? -dx : dx;
      const float ox = acrossMost ? 0.0f : (outwardX > 0.0f ? 1.0f : -1.0f);
      const float oy = acrossMost ? kNativeRows * (outwardY > 0.0f ? 1.0f : -1.0f) : 0.0f;
      Rgba clear0 = colour[a], clear1 = colour[b];
      clear0.alpha = clear1.alpha = 0.0f;
      Triangle2d first, second;   // the strip of the edge and its extension, as two triangles
      first.x0 = x[a], first.y0 = y[a], first.x1 = x[b], first.y1 = y[b], first.x2 = x[b] + ox, first.y2 = y[b] + oy;
      first.colour0 = colour[a], first.colour1 = colour[b], first.colour2 = clear1;
      second.x0 = x[a], second.y0 = y[a], second.x1 = x[b] + ox, second.y1 = y[b] + oy, second.x2 = x[a] + ox, second.y2 = y[a] + oy;
      second.colour0 = colour[a], second.colour1 = clear1, second.colour2 = clear0;
      first.blend = second.blend = Blend2d::Alpha;
      layer.triangles.push_back(first);
      layer.triangles.push_back(second);
    }
  }
}

}  // namespace kamata::render::hud
