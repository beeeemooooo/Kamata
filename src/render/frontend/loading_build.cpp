#include "render/frontend/loading_build.h"

#include <string>
#include <utility>

#include "render/frontend/screen_sprite.h"

namespace kamata::render {

namespace {

constexpr float kAlphaOne = 128.0f;   // the chip's 0x80

}  // namespace

core::Outcome<ScreenDraw> buildLoadingDraw(const view::LoadingFrame& frame, float imageWidth, float imageHeight) {
  using Result = core::Outcome<ScreenDraw>;
  ScreenDraw draw;
  for (const view::LoadingLayer& layer : frame.layers) {
    if (layer.alpha == 0) continue;   // the chip's alpha test (above 0) turns the whole layer away
    for (const view::LoadingPiece& piece : layer.pieces) {
      ScreenQuad quad;
      if (!spriteQuad(quad, {piece.x0, piece.y0, piece.u0, piece.v0}, {piece.x1, piece.y1, piece.u1, piece.v1}, imageWidth, imageHeight, 0.0f, kScreenHeight)) continue;
      setColour(quad, 1.0f, 1.0f, 1.0f, static_cast<float>(layer.alpha) / kAlphaOne);
      quad.image = kLoadingImage;
      quad.blend = ScreenBlend::Add;
      draw.quads.push_back(quad);
    }
  }
  if (!withinCapacity(draw)) return Result::failure("the loading screen's draw holds " + std::to_string(draw.quads.size()) + " primitives, over the capacity");
  return Result::success(std::move(draw));
}

}  // namespace kamata::render
