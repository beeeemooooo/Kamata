#include "render/frontend/cinematic_layer.h"

#include <algorithm>

#include "render/frontend/cinematic_effects_layer.h"

namespace kamata::render {

namespace {

constexpr float kGameAlphaOne = 128.0f;   // the chip's 0x80

Quad2d fill(float x, float y, float width, float height, Rgba colour, Blend2d blend) {
  Quad2d quad;
  quad.x = x;
  quad.y = y;
  quad.width = width;
  quad.height = height;
  quad.colour = colour;
  quad.blend = blend;
  return quad;
}

float layerWidthOf(float aspect) { return std::clamp(kLayer2dShownRows * aspect, kLayer2dWidth, kLayer2dMaxWidth); }

// The quads from `firstQuad` and every triangle, built in the game's 640 x 448, moved to their place in the layer (`fillScreenX`, `fillScreenY`): the 640 columns centred, enlarged by `screen`. Sizes scale with the zoom.
void place(Layer2d& layer, const ScreenFill& screen, std::size_t firstQuad) {
  if (screen == ScreenFill{} && layer.width == kLayer2dWidth) return;   // the game's screen as it is: not even a rounding of the arithmetic below
  const float w = layer.width;
  for (std::size_t i = firstQuad; i < layer.quads.size(); ++i) {
    Quad2d& q = layer.quads[i];
    q.x = fillScreenX(screen, w, q.x);
    q.y = fillScreenY(screen, q.y);
    q.width *= screen.zoom;
    q.height *= screen.zoom;
    q.pivotX = fillScreenX(screen, w, q.pivotX);
    q.pivotY = fillScreenY(screen, q.pivotY);
  }
  for (Triangle2d& t : layer.triangles) {
    t.x0 = fillScreenX(screen, w, t.x0), t.y0 = fillScreenY(screen, t.y0);
    t.x1 = fillScreenX(screen, w, t.x1), t.y1 = fillScreenY(screen, t.y1);
    t.x2 = fillScreenX(screen, w, t.x2), t.y2 = fillScreenY(screen, t.y2);
  }
}

}  // namespace

Layer2d cinematicLayer(const view::CinematicFrame& frame, float aspect, const CinematicLayerPictures& pictures, const ScreenFill& screen) {
  Layer2d layer;
  layer.width = layerWidthOf(aspect);
  if (frame.letterbox) {   // the layer's whole width; only the lines move with the fill (an enlarged band pushes them off the output)
    for (const view::CinematicBar& bar : view::kCinematicBars) {
      const float top = fillScreenY(screen, bar.topLine), bottom = fillScreenY(screen, bar.bottomLine);
      layer.quads.push_back(fill(0.0f, top, layer.width, bottom - top, {0.0f, 0.0f, 0.0f, 1.0f}, Blend2d::Alpha));
    }
  }
  const std::size_t effects = layer.quads.size();
  appendCinematicEffects(layer, frame, pictures);
  place(layer, screen, effects);
  return layer;
}

Layer2d cinematicPreGradeLayer(const view::CinematicFrame& frame, float aspect, const CinematicLayerPictures& pictures, const ScreenFill& screen) {
  Layer2d layer;
  layer.width = layerWidthOf(aspect);
  appendCinematicRings(layer, frame, pictures);
  place(layer, screen, 0);
  return layer;
}

}  // namespace kamata::render
