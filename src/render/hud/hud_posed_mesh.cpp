#include "render/hud/hud_posed_mesh.h"

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/rotation.h"
#include "core/trig.h"
#include "render/hud/hud_mesh_draw.h"

namespace kamata::render::hud {
namespace {

// The pose's matrix of `0x2589B8` as the original builds it, for a vertex: the mesh's units over 16 (the vector's fourth lane is 1 / 16 too, so the translation row's 260 is 16.25 units), the
// squeeze, the turn about y and then x (the angle about z is 0 in the countdown), then the scale and the position. A vertex of a slanted glyph has its x moved by a quarter of its y first
// (integers, `0x2589B8`'s `x - y / 4`).
constexpr float kLift = 260.0f;
constexpr std::int32_t kSlantDivisor = 4;

// `0x2596B8`: the width of a string at `scale`, minus a half of it. The loop adds a word for each character after the first and then one for the terminator (the font's `terminatorAdvance`: the
// original reads one word too many). Its immediates are 90.0 and 0.0625.
float minusHalfWidth(const assets::HudMeshFont& font, const std::string& text, float scale) {
  constexpr float kCell = 90.0f, kUnit = 0.0625f;
  float sum = 0.0f;
  for (std::size_t i = 1; i <= text.size(); ++i) {
    const float advance = i < text.size() ? font.advance[meshIndex(text[i])] : font.terminatorAdvance;
    sum = sum + (advance + kCell) * scale * kUnit;
  }
  return -sum * 0.5f;
}

}  // namespace

void appendPosedText(Layer2d& layer, const assets::HudMeshFont& font, const draw::PosedText& call, const Rgba& colour) {
  const core::Mat4 turnY = core::rotationY(call.turnY), turnX = core::rotationX(call.turnX);
  const float scale = call.scale;
  float cursor = call.x;
  if (call.centred) cursor += minusHalfWidth(font, call.text, scale);
  for (std::size_t i = 0; i < call.text.size(); ++i) {
    const std::size_t index = meshIndex(call.text[i]);
    if (index > 0) {
      const float at = cursor;
      appendStrips(
          layer, font.glyphs[index - 1],
          [&](const assets::HudMeshVertex& v) {
            const std::int32_t across = call.slant ? static_cast<std::int32_t>(v.x) - static_cast<std::int32_t>(v.y) / kSlantDivisor : static_cast<std::int32_t>(v.x);
            const core::Vec4 row{static_cast<float>(across) / kSixteenths, static_cast<float>(v.y) / kSixteenths * kVerticalFactor + kLift / kSixteenths, static_cast<float>(v.z) / kSixteenths, 1.0f};
            const core::Vec4 turned = core::transform(turnX, core::transform(turnY, row));
            return Point{turned.x * scale + at, turned.y * scale + call.y};
          },
          [&](const assets::HudMeshVertex&) { return colour; });
    }
    if (i + 1 < call.text.size()) cursor += nextCursor(font, call.text[i], call.text[i + 1], scale);
  }
}

void appendDash(Layer2d& layer, const assets::HudCountdown& countdown, const draw::Dash& call, const std::array<Rgba, 3>& colours) {
  // The layers' centres in the 640 x 448 screen: the light layer's at (320, 220), the grey one 2 across and down from it, the shadow 8 across and 6 down (`0x256828`).
  constexpr std::array<std::array<std::int32_t, 2>, 3> kCentre = {{{0x148, 0xE2}, {0x142, 0xDE}, {0x140, 0xDC}}};
  const float first = static_cast<float>(call.index) * countdown.ringDegree * countdown.ringStep + countdown.ringHalfTurn;
  const float last = (static_cast<float>(call.index) + countdown.ringLength) * countdown.ringDegree * countdown.ringStep + countdown.ringHalfTurn;
  const float outer = static_cast<float>((call.radius << 2) / 3), inner = static_cast<float>(call.radius);
  for (std::size_t step = 0; step < 3; ++step) {
    const std::size_t layerIndex = 2 - step;   // the original draws the shadow, the grey and the light layer in that order; the layer's reversal needs them the other way
    const auto vertex = [&](float angle, float radius) {
      return Point{static_cast<float>(kCentre[layerIndex][0] + static_cast<std::int32_t>(core::gameCos(angle) * radius)),
                   static_cast<float>(kCentre[layerIndex][1] + static_cast<std::int32_t>(core::gameSin(angle) * radius * countdown.ringSqueeze))};
    };
    const std::array<Point, 4> v = {vertex(first, outer), vertex(first, inner), vertex(last, outer), vertex(last, inner)};
    for (std::size_t t = 0; t < 2; ++t) {
      Triangle2d triangle;
      triangle.x0 = v[t].x; triangle.y0 = v[t].y; triangle.x1 = v[t + 1].x; triangle.y1 = v[t + 1].y; triangle.x2 = v[t + 2].x; triangle.y2 = v[t + 2].y;
      triangle.colour0 = triangle.colour1 = triangle.colour2 = colours[layerIndex];
      triangle.blend = Blend2d::Alpha;
      layer.triangles.push_back(triangle);
    }
  }
}

}  // namespace kamata::render::hud
