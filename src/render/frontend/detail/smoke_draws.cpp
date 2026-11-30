#include <cmath>

#include "core/rotation.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/projection.h"

namespace kamata::render::detail {

namespace {

// The game draws a picture of 640 columns and 224 field lines through a projection whose two angles the camera facts carry: the focal length is `320 / tan(half horizontal)` (x scale 1.0), a column at a depth is
// `depth / focal` course units wide and a field line `depth / (yScale focal)` high. The sprite (`0x209EA0`) divides its size by `W = depth / focal` (the view depth over the focal length): its half width is
// `size / W` sixteenths of a column, which is `size / 16` course units whatever the focal, and its half height is half of that number in field lines (docs/behaviour/render-smoke.md 1).
constexpr float kHalfColumns = kReferenceColumns / 2.0f, kHalfFieldLines = kReferenceRows / 4.0f;
constexpr float kHalfWidthPerSize = 1.0f / 16.0f;
constexpr float kHalfHeightPerSize = 1.0f / 32.0f;
// The game draws only a particle with `W >= 0.1` (the float at `gp - 0x7B60` = `0x332B10` in the executable's data section; a code constant here, the word is not read at load): depth at least this much of the focal length.
constexpr float kNearLimitPerFocal = 0.1f;
// The original draws a particle whose centre lies within the chip's coordinate range (2048 pixels either side of the picture's centre less a margin: 0x1001 to 0xEFFF in 1/16 pixel).
constexpr float kGuardBand = 1791.0f;

// The byte over 128 (the chip's one for a colour and an alpha that are modulated or blended).
constexpr float kOne = 1.0f / 128.0f;
// The mask's vertex colour: white, the byte 255 (the modulate then holds the product at one); a layer's texture offsets are 1/16 texel of a picture of 32 texels.
constexpr float kWhiteByte = 255.0f;
constexpr float kOffsetUnitsPerPicture = 16.0f * 32.0f;
// What one particle adds to the frame's own geometry: three quads of four vertices and six indices.
constexpr std::uint32_t kQuadsPerParticle = 3, kVerticesPerParticle = 4 * kQuadsPerParticle, kIndicesPerParticle = 6 * kQuadsPerParticle;

// Appends one quad (its four corners, then the two triangles) and returns the draw of it.
Draw addQuad(EffectGeometry& effects, MaterialId material, const core::Vec4& centre, const core::Vec4& right, const core::Vec4& down, const float colour[4], float u0, float v0) {
  const auto first = static_cast<std::uint32_t>(effects.vertices.size());
  for (int corner = 0; corner < 4; ++corner) {
    const float sx = (corner & 1) != 0 ? 1.0f : -1.0f, sy = (corner & 2) != 0 ? 1.0f : -1.0f;
    SceneVertex v;
    v.position[0] = centre.x + sx * right.x + sy * down.x;
    v.position[1] = centre.y + sx * right.y + sy * down.y;
    v.position[2] = centre.z + sx * right.z + sy * down.z;
    for (int c = 0; c < 4; ++c) v.colour[c] = colour[c];
    v.uv[0] = u0 + static_cast<float>(corner & 1);
    v.uv[1] = v0 + static_cast<float>((corner >> 1) & 1);
    effects.vertices.push_back(v);
  }
  const auto firstIndex = static_cast<std::uint32_t>(effects.indices.size());
  for (const std::uint32_t i : {0u, 1u, 2u, 2u, 1u, 3u}) effects.indices.push_back(first + i);
  Draw draw;
  draw.mesh = kEffectMesh;
  draw.firstIndex = firstIndex;
  draw.indexCount = 6;
  draw.material = material;
  draw.transform = 0;
  return draw;
}

}  // namespace

core::Status addSmokeDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn) {
  const view::CameraFacts& camera = drawn.camera;
  if (!view::isPosed(camera)) return core::done();
  if (drawn.particles.count * kVerticesPerParticle + stream.effects.vertices.size() > kMaxEffectVertices || drawn.particles.count * kIndicesPerParticle + stream.effects.indices.size() > kMaxEffectIndices) {
    return core::failed("the particles need more effect geometry than a frame holds");
  }
  const core::Vec4& right = camera.pose.row[0];
  const core::Vec4& down = camera.pose.row[1];
  const core::Vec4& forward = camera.pose.row[2];
  const core::Vec4& eye = camera.pose.row[3];
  const GamePicture picture = gamePictureOf(camera);
  const float tanHalf = picture.tanDown, tanHalfAcross = picture.tanAcross, focal = picture.focal;   // the game's focal length (its x scale is 1.0)
  std::vector<Draw>& draws = stream.draws[static_cast<std::size_t>(PassKind::Smoke)];
  for (std::size_t i = 0; i < drawn.particles.count; ++i) {
    const view::ParticleFact& p = drawn.particles.particles[i];
    const float dx = p.position.x - eye.x, dy = p.position.y - eye.y, dz = p.position.z - eye.z;
    const float depth = dx * forward.x + dy * forward.y + dz * forward.z;
    if (!(depth >= kNearLimitPerFocal * focal)) continue;   // nearer than the game's limit (also behind the camera)
    const float x = (dx * right.x + dy * right.y + dz * right.z) / (depth * tanHalfAcross);   // the picture's coordinates, 1 at its edge
    const float y = (dx * down.x + dy * down.y + dz * down.z) / (depth * tanHalf);
    if (std::fabs(x) * kHalfColumns > kGuardBand || std::fabs(y) * kHalfFieldLines > kGuardBand) continue;   // the guard band in columns and in field lines
    // The sprite is a quad facing the camera: `size / 16` course units half wide, and half that number of field lines half high (a field line is `depth tanHalf / 112` of the world high at its depth).
    const float halfWidth = p.size * kHalfWidthPerSize;
    const float halfHeight = p.size * kHalfHeightPerSize * focal * tanHalf / kHalfFieldLines;
    core::Vec4 rightAxis = {right.x * halfWidth, right.y * halfWidth, right.z * halfWidth, 0.0f};
    core::Vec4 downAxis = {down.x * halfHeight, down.y * halfHeight, down.z * halfHeight, 0.0f};
    const core::Vec4 centre = {p.position.x, p.position.y, p.position.z, 1.0f};
    // The mask: white (255, the product with a texel of the picture is held at one) at the particle's alpha; the layers: the particle's tint at alpha 0x80, each shifted by its texture offsets
    // (1/16 texel of a picture of 32 texels).
    const float mask[4] = {kWhiteByte * kOne, kWhiteByte * kOne, kWhiteByte * kOne, static_cast<float>(p.alpha) * kOne};
    const float tint[4] = {static_cast<float>(p.colour[0]) * kOne, static_cast<float>(p.colour[1]) * kOne, static_cast<float>(p.colour[2]) * kOne, 1.0f};
    draws.push_back(addQuad(stream.effects, scene.smoke.mask, centre, rightAxis, downAxis, mask, 0.0f, 0.0f));
    draws.push_back(addQuad(stream.effects, scene.smoke.layerOne, centre, rightAxis, downAxis, tint, static_cast<float>(p.texture[0]) / kOffsetUnitsPerPicture, static_cast<float>(p.texture[1]) / kOffsetUnitsPerPicture));
    draws.push_back(addQuad(stream.effects, scene.smoke.layerTwo, centre, rightAxis, downAxis, tint, static_cast<float>(p.texture[2]) / kOffsetUnitsPerPicture, static_cast<float>(p.texture[3]) / kOffsetUnitsPerPicture));
  }
  return core::done();
}

}  // namespace kamata::render::detail
