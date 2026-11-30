#include "render/menu/menu_ending_layer.h"

#include "render/menu/chip_space.h"

namespace kamata::render::menu {

namespace {

constexpr float kScreenWidth = 640.0f, kCentreX = 320.0f, kCentreY = 224.0f;
constexpr float kFixScale = 128.0f;   // the chip's FIX: 0x80 is 1

// [observed @ 0x2389A0, 0x238E48] the edges of the solid bar and of its gradient, top then bottom, in the chip's Y.
struct BarEdges {
  float topSolidEnd, topFadeEnd, bottomFadeStart, bottomSolidStart;
};
constexpr BarEdges kBars{0x7A60, 0x7B00, 0x8500, 0x85A0};
constexpr BarEdges kWideBars{0x7D00, 0x7DA0, 0x8260, 0x8300};
constexpr float kScreenTop = static_cast<float>(chip::kOriginYSixteenths), kScreenBottom = 0x8700;

Quad2d blackQuad(float y0, float y1) {
  Quad2d q;
  q.x = 0.0f;
  q.y = y0;
  q.width = kScreenWidth;
  q.height = y1 - y0;
  q.colour = Rgba{0.0f, 0.0f, 0.0f, 1.0f};
  q.blend = Blend2d::Alpha;
  return q;
}

// A strip from opaque black at `opaqueY` to clear at `clearY`, the full width.
void gradient(float opaqueY, float clearY, std::vector<Triangle2d>& out) {
  const Rgba opaque{0.0f, 0.0f, 0.0f, 1.0f}, clear{0.0f, 0.0f, 0.0f, 0.0f};
  Triangle2d a;
  a.x0 = 0.0f, a.y0 = opaqueY, a.x1 = kScreenWidth, a.y1 = opaqueY, a.x2 = 0.0f, a.y2 = clearY;
  a.colour0 = opaque, a.colour1 = opaque, a.colour2 = clear;
  Triangle2d b;
  b.x0 = kScreenWidth, b.y0 = opaqueY, b.x1 = kScreenWidth, b.y1 = clearY, b.x2 = 0.0f, b.y2 = clearY;
  b.colour0 = opaque, b.colour1 = clear, b.colour2 = clear;
  out.push_back(a);
  out.push_back(b);
}

}  // namespace

std::optional<Quad2d> endingPicture(std::uint32_t slot, std::uint32_t alpha, std::uint32_t width, std::uint32_t height, float zoom, const MenuEndingArt& art) {
  const std::uint32_t fix = view::ending_helpers::pictureFix(alpha);   // the FIX field keeps the alpha's low byte (0x7FFFFFFF: 0xFF, twice the picture's colour; 0x80000000: 0)
  if (fix == 0 || slot >= art.slots.size() || art.slots[slot].texture == kNoTexture || width == 0 || height == 0) return std::nullopt;
  const MenuEndingArt::Picture& picture = art.slots[slot];
  Quad2d q;
  q.width = static_cast<float>(width) * zoom;
  q.height = static_cast<float>(height) * zoom;
  q.x = kCentreX - q.width / 2.0f;
  q.y = kCentreY - q.height / 2.0f;
  // The sprite's texture coordinates run from half a texel to the size plus half (sixteenths 8 to size * 16 + 8) of the sheet the pack's picture fills.
  q.u0 = 0.5f / static_cast<float>(picture.width);
  q.v0 = 0.5f / static_cast<float>(picture.height);
  q.u1 = (static_cast<float>(width) + 0.5f) / static_cast<float>(picture.width);
  q.v1 = (static_cast<float>(height) + 0.5f) / static_cast<float>(picture.height);
  q.texture = picture.texture;
  q.colour = Rgba{1.0f, 1.0f, 1.0f, static_cast<float>(fix) / kFixScale};
  q.blend = Blend2d::Additive;
  q.filter = Filter2d::Linear;   // TEX1_2 = 5
  return q;
}

EndingBars endingBars(bool wide) {
  const BarEdges& e = wide ? kWideBars : kBars;
  EndingBars out;
  out.quads.push_back(blackQuad(chip::layerY(kScreenTop), chip::layerY(e.topSolidEnd)));
  out.quads.push_back(blackQuad(chip::layerY(e.bottomSolidStart), chip::layerY(kScreenBottom)));
  gradient(chip::layerY(e.topSolidEnd), chip::layerY(e.topFadeEnd), out.triangles);
  gradient(chip::layerY(e.bottomSolidStart), chip::layerY(e.bottomFadeStart), out.triangles);
  return out;
}

}  // namespace kamata::render::menu
