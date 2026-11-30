#include "render/hud/hud_shapes.h"

namespace kamata::render::hud {
namespace {

// The routines' own colours, as the graphics chip takes them: bytes of an untextured primitive are the colour (no division by 128), the alpha 0x80 is opaque and blends by alpha / 128.
constexpr Rgba kRed{240.0f / 255.0f, 0.0f, 0.0f, 1.0f};
constexpr Rgba kBand{0.0f, 0.0f, 0.0f, 76.0f / 128.0f};      // alpha 0x4C
constexpr Rgba kGrey{112.0f / 255.0f, 112.0f / 255.0f, 112.0f / 255.0f, 1.0f};
constexpr Rgba kRuleColour{0.80f, 0.125f, 0.04f, 1.0f};       // the colour table's word 0xE2 (ours: a designed red, near the look of the original's rule)

// A polygon of the original covers one row less than its height, a line two rows ending at its y (measured against Fukami's frame t-4806: the label bracket's bar of 14 is 13 rows and its
// rule rows 13 and 14 below the top; the lap row's bar of 16 is 15 and its rule rows 15 and 16; the rule under the lap record is rows 14 and 15 of its band).
constexpr float kLineRows = 2.0f;

Quad2d flat(float x, float y, float width, float height, const Rgba& colour) {
  Quad2d quad;
  quad.x = x;
  quad.y = y;
  quad.width = width;
  quad.height = height;
  quad.colour = colour;
  quad.blend = Blend2d::Alpha;
  return quad;
}

// A horizontal line from x to x + length, at row y (its second row).
void line(Layer2d& layer, float x, float y, float length, const Rgba& colour) { layer.quads.push_back(flat(x, y - (kLineRows - 1.0f), length, kLineRows, colour)); }

// The corner of a band the original cuts at a slant: the triangle of the polygon that the rectangles do not cover (Triangle2d, one flat colour).
void cornerTriangle(Layer2d& layer, float x0, float y0, float x1, float y1, float x2, float y2, const Rgba& colour) {
  Triangle2d triangle;
  triangle.x0 = x0;
  triangle.y0 = y0;
  triangle.x1 = x1;
  triangle.y1 = y1;
  triangle.x2 = x2;
  triangle.y2 = y2;
  triangle.colour0 = triangle.colour1 = triangle.colour2 = colour;
  triangle.blend = Blend2d::Alpha;
  layer.triangles.push_back(triangle);
}

}  // namespace

void appendFrame(Layer2d& layer, const draw::Frame& call) {
  const float x = static_cast<float>(call.x), y = static_cast<float>(call.y);
  line(layer, x, y + 14.0f, 103.0f, kGrey);
  layer.quads.push_back(flat(x, y, 3.0f, 13.0f, kRed));
  layer.quads.push_back(flat(x + 3.0f, y, 97.0f, 13.0f, kBand));
  layer.quads.push_back(flat(x + 100.0f, y, 3.0f, 13.0f, kRed));
}

void appendRows(Layer2d& layer, const draw::Rows& call, bool mirrored) {
  const float x = static_cast<float>(call.x), y = static_cast<float>(call.y);
  const float direction = mirrored ? -1.0f : 1.0f;   // the two-player race's band runs to the left of x (`0x252E50` negates its x offsets)
  const auto across = [&](float from, float width) { return mirrored ? x - from - width : x + from; };
  // The rule first, then the polygon (158, 0), (0, 0), (0, 32), (170, 32), (170, 16) of one flat colour: a rectangle and the cut corner. The band covers the rule's rows; the first
  // thing drawn is on top (hud.md 9.2), so the rule is seen at its full strength, as in Fukami's frame (the lap record's rule is (204, 32, 10), not darkened by the band).
  line(layer, across(0.0f, 170.0f), y + 15.0f, 170.0f, kRuleColour);
  layer.quads.push_back(flat(across(0.0f, 158.0f), y, 158.0f, 31.0f, kBand));
  layer.quads.push_back(flat(across(158.0f, 12.0f), y + 16.0f, 12.0f, 15.0f, kBand));
  // The slanted edge down to the rule's first row only: the triangles are drawn over every quad, and the rule (rows y + 14 and y + 15) must stay on top of the band (measured, hud-state.md 3).
  cornerTriangle(layer, x + direction * 158.0f, y, x + direction * (158.0f + 12.0f * 14.0f / 16.0f), y + 14.0f, x + direction * 158.0f, y + 14.0f, kBand);
}

void appendLine(Layer2d& layer, const draw::Line& call) {
  const float x = static_cast<float>(call.x), y = static_cast<float>(call.y);
  line(layer, x, y + 16.0f, 190.0f, kGrey);
  layer.quads.push_back(flat(x, y, 3.0f, 15.0f, kRed));
  layer.quads.push_back(flat(x + 3.0f, y, 187.0f, 15.0f, kBand));
}

void appendStroke(Layer2d& layer, const draw::Stroke& call, const Rgba& colour) { line(layer, static_cast<float>(call.x), static_cast<float>(call.y), static_cast<float>(call.length), colour); }

void appendBox(Layer2d& layer, const draw::Box& call, bool twoPlayer) {
  // The polygon (466, 3), (458, 20), (640, 20), (640, 3): a rectangle to the screen's edge and the triangle of the slanted left side (8 to the left over 16 rows). The two-player race mirrors it
  // (the right side slanted, from x 0 to 174) and moves it `player * 0xE0` rows down (`0x253410`).
  constexpr float kTop = 3.0f, kBottom = 19.0f, kLeft = 466.0f, kRight = 640.0f, kMirroredEdge = 174.0f, kSlant = 8.0f;
  if (twoPlayer) {
    const float down = static_cast<float>(call.player * kPlayerRows);
    layer.quads.push_back(flat(0.0f, kTop + down, kMirroredEdge, kBottom - kTop, kBand));
    cornerTriangle(layer, kMirroredEdge, kTop + down, kMirroredEdge + kSlant, kBottom + down, kMirroredEdge, kBottom + down, kBand);
    return;
  }
  layer.quads.push_back(flat(kLeft, kTop, kRight - kLeft, kBottom - kTop, kBand));
  cornerTriangle(layer, kLeft, kTop, kLeft - kSlant, kBottom, kLeft, kBottom, kBand);
}

}  // namespace kamata::render::hud
