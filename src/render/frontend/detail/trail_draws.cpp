#include <algorithm>

#include "render/frontend/detail/draw_builders.h"

namespace kamata::render::detail {

namespace {

// A ribbon is a strip of 16 vertices (two for each of the ring's 8 entries): 14 triangles.
constexpr std::uint32_t kStripVertices = 2 * view::kTrailEntries, kStripTriangles = kStripVertices - 2, kStripIndices = 3 * kStripTriangles;
// The alpha rises by 0x40 for each step back through the ring, from 0 at the newest entry, and is held under the entry's level (`0x226A98`'s program 0x70, docs/behaviour/render-trails.md 1.4).
constexpr std::uint32_t kAlphaStep = 0x40;
// The byte over 128: the unit of a vertex colour and of an alpha in the scene's vertices (the material's `Over255` makes the colour the byte as it is).
constexpr float kOne = 1.0f / 128.0f;

// The world place of a point of the car's frame through a ring entry: the entry carries the point to the view of the tick it was made in, which the frame's camera turns back to the world (its pose's rows are the
// right, down and forward axes and the eye; the view's x, y and z are the distances along them).
void pushVertex(EffectGeometry& effects, const core::Mat4& localToView, const std::array<float, 3>& point, const std::array<std::uint8_t, 3>& colour, std::uint32_t alpha, const core::Mat4& pose) {
  const core::Vec4 v = core::transform(localToView, {point[0], point[1], point[2], 1.0f});
  SceneVertex out;
  out.position[0] = pose.row[3].x + v.x * pose.row[0].x + v.y * pose.row[1].x + v.z * pose.row[2].x;
  out.position[1] = pose.row[3].y + v.x * pose.row[0].y + v.y * pose.row[1].y + v.z * pose.row[2].y;
  out.position[2] = pose.row[3].z + v.x * pose.row[0].z + v.y * pose.row[1].z + v.z * pose.row[2].z;
  for (int c = 0; c < 3; ++c) out.colour[c] = static_cast<float>(colour[static_cast<std::size_t>(c)]) * kOne;
  out.colour[3] = static_cast<float>(alpha) * kOne;
  effects.vertices.push_back(out);
}

}  // namespace

core::Status addTrailDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn) {
  const view::CameraFacts& camera = drawn.camera;
  if (!view::isPosed(camera)) return core::done();
  std::vector<Draw>& draws = stream.draws[static_cast<std::size_t>(PassKind::LightTrails)];
  for (std::size_t i = 0; i < static_cast<std::size_t>(drawn.carCount) && i < scene.cars.size(); ++i) {
    const view::TrailFacts& trail = drawn.cars[i].trail;
    if (!trail.drawn) continue;
    if (trail.newest >= view::kTrailEntries) return core::failed("a car's light trails name an entry of the ring that does not exist");
    for (const SceneTrailRibbon& ribbon : scene.cars[i].trails) {
      if (trail.finished[ribbon.channel] != 0) continue;
      if (stream.effects.vertices.size() + kStripVertices > kMaxEffectVertices || stream.effects.indices.size() + kStripIndices > kMaxEffectIndices)
        return core::failed("the cars' light trails need more effect geometry than a frame holds");
      const auto first = static_cast<std::uint32_t>(stream.effects.vertices.size());
      const auto firstIndex = static_cast<std::uint32_t>(stream.effects.indices.size());
      std::uint32_t alpha = 0;
      std::uint32_t entry = trail.newest;
      std::uint32_t vertices = 0;
      for (int step = 0; step < view::kTrailEntries; ++step) {
        if ((trail.written & (1u << entry)) == 0) break;   // a ring the car pass has not filled: the original's strip program drops these vertices (its ADC rule), so the ribbon ends
        alpha = std::min<std::uint32_t>(alpha, trail.level[entry][ribbon.channel]);
        pushVertex(stream.effects, trail.localToView[entry], ribbon.a, ribbon.colourA, alpha, camera.pose);
        pushVertex(stream.effects, trail.localToView[entry], ribbon.b, ribbon.colourB, alpha, camera.pose);
        alpha += kAlphaStep;
        vertices += 2;
        entry = (entry + view::kTrailEntries - 1) % view::kTrailEntries;
      }
      if (vertices < 4) {   // not a triangle to draw: nothing was pushed that a draw names, and the vertices are dropped again
        stream.effects.vertices.resize(first);
        continue;
      }
      for (std::uint32_t j = 2; j < vertices; ++j)
        for (const std::uint32_t k : {j - 2, j - 1, j}) stream.effects.indices.push_back(first + k);
      Draw draw;
      draw.mesh = kEffectMesh;
      draw.firstIndex = firstIndex;
      draw.indexCount = 3 * (vertices - 2);
      draw.material = scene.trails.material;
      draw.transform = 0;
      draws.push_back(draw);
    }
  }
  return core::done();
}

}  // namespace kamata::render::detail
