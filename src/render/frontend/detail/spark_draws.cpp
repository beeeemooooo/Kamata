#include <algorithm>
#include <cmath>

#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/projection.h"
#include "view/effects/spark_age.h"

namespace kamata::render::detail {

namespace {

// The game draws each spark as three lines of the picture's own lines (`0x2A2EF0`, docs/behaviour/render-sparks.md 4): two from the far end of its path to its position, one field line above and below (the far end a whole line off
// and the position half of one), and one from the far end to the near point. The picture's units are 640 columns and 224 field lines; a field line is `depth tanHalf / 112` of the world high at its depth.
constexpr float kHalfFieldLines = kReferenceRows / 4.0f;
// The game keeps a spark whose far end or whose position lies inside the picture (the chip's window, 1/16 of a pixel inside 2048: 0x6C01 to 0x93FF in x, 0x7901 to 0x86FF in y).
constexpr float kWindowColumns = 5119.0f / 16.0f;                 // the window's half width in columns, 319.94
constexpr float kWindowFieldLines = 1791.0f / 16.0f;              // its half height in field lines, 111.94
// A spark nearer than this many of the game's depth units is not drawn (the draw divides 340 by the camera's focal length and compares the whole number of the depth with it), and one farther than six times the
// focal length over the reference's is drawn dimmer, its alpha shifted by two.
constexpr float kNearLimitNumerator = 340.0f;
constexpr float kDimDepthPerReference = 6.0f;
constexpr int kDimShift = 2;
constexpr float kDepthTooLargeForInteger = 2147483648.0f;
// The vertex colours (bytes): the body of a line, its far end's head and the dark end.
constexpr int kBodyRed = 0x62;
constexpr int kDarkRed = 0x10;
constexpr int kHeadRed = 0x80, kHeadGreen = 0x80, kHeadBlue = 0x62;
// A line is a quad of four vertices and two triangles; a spark has three.
constexpr std::uint32_t kLinesPerSpark = 3, kVerticesPerLine = 4, kIndicesPerLine = 6;
// The byte over 128: the unit of the scene's vertex colour and alpha (the material's `Over255` makes the colour the byte as it is), as the trails' vertices.
constexpr float kOne = 1.0f / 128.0f;

// A point of the world as the game's picture sees it: the angles' tangents (x across, y down), and the view depth.
struct Seen {
  float x, y, depth;
};

struct Colour {
  int red, green, blue, alpha;
};

// The camera the lines are drawn through: its axes and eye, the game's picture, and the line's width as a tangent.
struct SparkCamera {
  const core::Vec4& right;
  const core::Vec4& down;
  const core::Vec4& forward;
  const core::Vec4& eye;
  GamePicture picture;
  float lineTan;   // the tangent of the angle a line's width subtends: one field line of the picture, and never less than one pixel of the render
};

Seen seen(const SparkCamera& sight, const core::Vec4& point) {
  const float dx = point.x - sight.eye.x, dy = point.y - sight.eye.y, dz = point.z - sight.eye.z;
  const float depth = dx * sight.forward.x + dy * sight.forward.y + dz * sight.forward.z;
  if (!(depth > 0.0f)) return {0.0f, 0.0f, depth};
  return {(dx * sight.right.x + dy * sight.right.y + dz * sight.right.z) / depth, (dx * sight.down.x + dy * sight.down.y + dz * sight.down.z) / depth, depth};
}

// The game's whole number of the depth, as a float (the projection leaves it in the point's w lane as an integer).
float wholeDepth(float depth) { return depth < kDepthTooLargeForInteger && depth > -kDepthTooLargeForInteger ? static_cast<float>(static_cast<std::int32_t>(depth)) : depth; }

bool inWindow(const SparkCamera& sight, const Seen& s) {
  return std::fabs(s.x / sight.picture.tanAcross) * (kReferenceColumns / 2.0f) <= kWindowColumns && std::fabs(s.y / sight.picture.tanDown) * kHalfFieldLines <= kWindowFieldLines;
}

// One end of a line: the world point moved down by `fieldLines` field lines of the picture at its own depth.
core::Vec4 lowered(const SparkCamera& sight, const core::Vec4& point, float depth, float fieldLines) {
  const float shift = fieldLines * depth * sight.picture.tanDown / kHalfFieldLines;
  return {point.x + sight.down.x * shift, point.y + sight.down.y * shift, point.z + sight.down.z * shift, 1.0f};
}

void pushVertex(EffectGeometry& effects, const core::Vec4& place, const Colour& colour) {
  SceneVertex v;
  v.position[0] = place.x;
  v.position[1] = place.y;
  v.position[2] = place.z;
  v.colour[0] = static_cast<float>(colour.red) * kOne;
  v.colour[1] = static_cast<float>(colour.green) * kOne;
  v.colour[2] = static_cast<float>(colour.blue) * kOne;
  v.colour[3] = static_cast<float>(colour.alpha) * kOne;
  effects.vertices.push_back(v);
}

// A line from `from` to `to` (world points) as a quad one field line wide (two rows of the picture's 448, `2 * height / 448` pixels of the render, one pixel at least), its colour shaded from one end to the other (the game's lines
// are Gouraud). The quad is widened across the line in the picture's plane: half the width to each side at each end's own depth.
void pushLine(EffectGeometry& effects, const SparkCamera& sight, const core::Vec4& from, const Colour& fromColour, const core::Vec4& to, const Colour& toColour) {
  const Seen a = seen(sight, from), b = seen(sight, to);
  float acrossX = 0.0f, acrossY = 1.0f;   // the line's perpendicular in the picture's plane (the tangents' scale is the same in x and y)
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float length = core::horizontalLength(dx, dy);
  if (length > 0.0f) {
    acrossX = -dy / length;
    acrossY = dx / length;
  }
  const core::Vec4* ends[2] = {&from, &to};
  const Seen* at[2] = {&a, &b};
  const Colour* colours[2] = {&fromColour, &toColour};
  const auto first = static_cast<std::uint32_t>(effects.vertices.size());
  for (int end = 0; end < 2; ++end) {
    const float half = 0.5f * sight.lineTan * at[end]->depth;
    for (const float side : {1.0f, -1.0f}) {
      const float ox = acrossX * half * side, oy = acrossY * half * side;
      const core::Vec4 place = {ends[end]->x + sight.right.x * ox + sight.down.x * oy, ends[end]->y + sight.right.y * ox + sight.down.y * oy, ends[end]->z + sight.right.z * ox + sight.down.z * oy, 1.0f};
      pushVertex(effects, place, *colours[end]);
    }
  }
  for (const std::uint32_t i : {0u, 1u, 2u, 2u, 1u, 3u}) effects.indices.push_back(first + i);
}

// The three lines of a spark, `farSeen` and `positionSeen` its two ends as the camera sees them. The spark's life byte `b` is the draw's green and alpha, `dim` the alpha's extra shift of a far spark.
void pushSpark(EffectGeometry& effects, const SparkCamera& sight, const view::Spark& spark, const Seen& farSeen, const Seen& positionSeen, int dim) {
  const core::Vec4& far = spark.pathFar;
  const core::Vec4& position = spark.position;
  const core::Vec4& near = spark.pathNear;
  const int b = spark.life;
  const Colour body = {kBodyRed, b >> 2, 0, b >> (dim + 1)};
  const Colour dark = {kDarkRed, 0, 0, 0};
  const Colour head = {kHeadRed, kHeadGreen, kHeadBlue, b >> dim};
  const Colour tail = {kHeadRed, b, 0, 0};
  pushLine(effects, sight, lowered(sight, far, farSeen.depth, 1.0f), body, lowered(sight, position, positionSeen.depth, 0.5f), dark);
  pushLine(effects, sight, lowered(sight, far, farSeen.depth, -1.0f), body, lowered(sight, position, positionSeen.depth, -0.5f), dark);
  pushLine(effects, sight, far, head, near, tail);
}

// What one call's sparks are drawn with: the camera, the game's two depth limits and where the call's lines start in the frame's own geometry.
struct SparkPass {
  SparkCamera sight;
  float nearLimit;
  float dimDepth;
  std::uint32_t firstIndex;
};

SparkPass beginSparks(const CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, float zoom) {
  const GamePicture picture = gamePictureOf(camera);
  const float pixelTan = picture.tanDown / (static_cast<float>(stream.frame.renderHeight) * 0.5f * zoom);
  const SparkCamera sight = {camera.pose.row[0], camera.pose.row[1], camera.pose.row[2], camera.pose.row[3], picture, std::max(picture.tanDown / kHalfFieldLines, pixelTan)};
  return {sight, kNearLimitNumerator / picture.focal, kDimDepthPerReference * picture.focal / scene.effects.referenceFocal, static_cast<std::uint32_t>(stream.effects.indices.size())};
}

// One live spark through the game's tests (its far end or its position inside the picture, both beyond the near limit) and, if it passes, its three lines.
core::Status drawSpark(EffectGeometry& effects, const SparkPass& pass, const view::Spark& spark) {
  const Seen far = seen(pass.sight, spark.pathFar), position = seen(pass.sight, spark.position);
  const float farWhole = wholeDepth(far.depth), positionWhole = wholeDepth(position.depth);
  if (!(farWhole >= pass.nearLimit && positionWhole >= pass.nearLimit)) return core::done();   // also a depth that is not a number
  if (!inWindow(pass.sight, far) && !inWindow(pass.sight, position)) return core::done();
  // (The cinematic's particles cannot overflow this: 8 emitters of 96 particles are at most 768 sparks, 9,216 of the 65,536 vertices, and nothing else fills the effect geometry before them.)
  if (effects.vertices.size() + kLinesPerSpark * kVerticesPerLine > kMaxEffectVertices || effects.indices.size() + kLinesPerSpark * kIndicesPerLine > kMaxEffectIndices) {
    return core::failed("the sparks need more effect geometry than a frame holds");
  }
  pushSpark(effects, pass.sight, spark, far, position, pass.dimDepth < farWhole ? kDimShift : 0);
  return core::done();
}

// The call's lines as one draw of the sparks pass.
void endSparks(CommandStream& stream, const Scene& scene, const SparkPass& pass) {
  const auto indexCount = static_cast<std::uint32_t>(stream.effects.indices.size()) - pass.firstIndex;
  if (indexCount == 0) return;
  Draw draw;
  draw.mesh = kEffectMesh;
  draw.firstIndex = pass.firstIndex;
  draw.indexCount = indexCount;
  draw.material = scene.sparks.material;
  draw.transform = 0;
  stream.draws[static_cast<std::size_t>(PassKind::Sparks)].push_back(draw);
}

}  // namespace

core::Status addSparkDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, float zoom) {
  const view::CameraFacts& camera = drawn.camera;
  if (!view::isPosed(camera) || drawn.sparks.count == 0) return core::done();
  const SparkPass pass = beginSparks(stream, scene, camera, zoom);
  for (std::size_t burst = 0; burst < drawn.sparks.count; ++burst) {
    const view::SparkPlaces places = view::ageBurst(drawn.sparks.bursts[burst], scene.effects);
    for (std::size_t i = 0; i < view::kSparkPlaces; ++i) {
      if (places.state[i] != view::PlaceState::Live) continue;
      if (const core::Status s = drawSpark(stream.effects, pass, places.spark[i]); !s.ok()) return s;
    }
  }
  endSparks(stream, scene, pass);
  return core::done();
}

core::Status addCinematicSparkDraws(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const std::vector<view::CinematicParticle>& particles, float zoom) {
  // Deviation D2007: the game projects these particles with the previous row's camera (yaw only, the race's scales) and its own near and dim tests; they are drawn here through the scene's camera so that the cars occlude them
  // (docs/ledger/debt-register/D1300-up.md).
  if (!view::isPosed(camera) || particles.empty()) return core::done();
  const SparkPass pass = beginSparks(stream, scene, camera, zoom);
  for (const view::CinematicParticle& particle : particles) {
    // A particle's three points are a spark's (`0x2A2EF0` draws both the same three lines): the head its far end, the tail its position and the middle its near point; its alpha byte is the spark's life.
    view::Spark spark{};
    spark.pathFar = {particle.head[0], particle.head[1], particle.head[2], 1.0f};
    spark.pathNear = {particle.middle[0], particle.middle[1], particle.middle[2], 1.0f};
    spark.position = {particle.tail[0], particle.tail[1], particle.tail[2], 1.0f};
    spark.life = particle.alpha;
    if (const core::Status s = drawSpark(stream.effects, pass, spark); !s.ok()) return s;
  }
  endSparks(stream, scene, pass);
  return core::done();
}

}  // namespace kamata::render::detail
