#include "render/logo_pass/plan/logo_field.h"

#include <cmath>
#include <string>
#include <utility>

namespace kamata::render {

namespace {

float unit(std::uint8_t byte, float one) { return static_cast<float>(byte) / one; }

GpuPrim primitive(std::uint32_t kind, float x0, float y0, float x1, float y1, const float colour[4]) {
  GpuPrim p{};
  p.p0[0] = x0, p.p0[1] = y0, p.p1[0] = x1, p.p1[1] = y1;
  p.uv[2] = p.uv[3] = 1.0f;
  for (int i = 0; i < 4; ++i) p.colour[i] = colour[i];
  p.kind = kind;
  p.image = LOGO_NO_IMAGE;
  return p;
}

void add(LogoField& field, Mix mix, const GpuPrim& prim) {
  if (field.runs.empty() || field.runs.back().mix != mix) {
    field.runs.push_back({mix, static_cast<std::uint32_t>(field.prims.size()), 0});
  }
  field.prims.push_back(prim);
  ++field.runs.back().count;
}

}  // namespace

core::Outcome<LogoField> buildLogoField(const LogoDraw& draw, std::uint32_t imageCount) {
  using Result = core::Outcome<LogoField>;
  if (!withinCapacity(draw)) {
    return Result::failure(std::to_string(draw.triangles.size()) + " triangles, " + std::to_string(draw.sprites.size()) + " sprites and " + std::to_string(draw.points.size()) + " points are more than the " + std::to_string(kMaxLogoTriangles) +
                           ", " + std::to_string(kMaxLogoSprites) + " and " + std::to_string(kMaxLogoPoints) + " a field holds");
  }
  for (std::size_t i = 0; i < draw.sprites.size(); ++i) {
    if (draw.sprites[i].image >= imageCount) return Result::failure("sprite " + std::to_string(i) + " names image " + std::to_string(draw.sprites[i].image) + ", and there are " + std::to_string(imageCount));
  }
  LogoField field;
  field.prims.reserve(draw.triangles.size() + draw.sprites.size() + draw.points.size() + 1);
  const float one = static_cast<float>(kLogoAlphaOne);
  for (const LogoSprite& sprite : draw.sprites) {   // a textured vertex colour is modulated: 0x80 is one
    const float colour[4] = {unit(sprite.colour.red, one), unit(sprite.colour.green, one), unit(sprite.colour.blue, one), unit(sprite.colour.alpha, one)};
    GpuPrim p = primitive(LOGO_KIND_RECT, sprite.x0, sprite.y0, sprite.x1, sprite.y1, colour);
    p.uv[0] = sprite.u0, p.uv[1] = sprite.v0, p.uv[2] = sprite.u1, p.uv[3] = sprite.v1;
    p.image = LOGO_SLOT_IMAGE + sprite.image;
    add(field, sprite.additive ? Mix::Add : Mix::Over, p);
  }
  for (const LogoPoint& point : draw.points) {   // one field pixel; the fog pulls the colour towards black
    const float x = std::floor(point.x), y = std::floor(point.y);
    const float fog = unit(point.fog, 255.0f);
    const float colour[4] = {unit(point.colour.red, 255.0f) * fog, unit(point.colour.green, 255.0f) * fog, unit(point.colour.blue, 255.0f) * fog, unit(point.colour.alpha, one)};
    add(field, Mix::Over, primitive(LOGO_KIND_RECT, x, y, x + 1.0f, y + 1.0f, colour));
  }
  if (draw.shade > 0.0f) {
    const float colour[4] = {0.0f, 0.0f, 0.0f, draw.shade};
    add(field, Mix::Over, primitive(LOGO_KIND_RECT, 0.0f, 0.0f, kLogoWidth, kLogoHeight, colour));
  }
  for (const LogoTriangle& t : draw.triangles) {   // the dots' streaks, the last of the game's lists: triangles added by the alpha
    const float colour[4] = {unit(t.colour.red, 255.0f), unit(t.colour.green, 255.0f), unit(t.colour.blue, 255.0f), unit(t.colour.alpha, one)};
    GpuPrim p = primitive(LOGO_KIND_TRIANGLE, t.x0, t.y0, t.x1, t.y1, colour);
    p.uv[0] = t.x2, p.uv[1] = t.y2;   // the third corner rides in the uv
    add(field, Mix::Add, p);
  }
  return Result::success(std::move(field));
}

}  // namespace kamata::render
