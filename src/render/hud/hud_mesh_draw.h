#pragma once
// What the HUD's mesh drawing shares (`0x2589B8`, formats/HUD.md 5 and 6): the tachometer's pointer, the message line's glyphs and the start countdown's all place a mesh of strips the same
// way, so the units and the strips' conversion to triangles live here. Pure, plain float.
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

}  // namespace kamata::render::hud
