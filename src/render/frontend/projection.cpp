#include "render/frontend/projection.h"

#include "assets/geometry/units.h"
#include "core/rotation.h"
#include "render/frontend/detail/matrix.h"

namespace kamata::render {

namespace {

using detail::concat;
using detail::translation;

constexpr float kPi = 2.0f * core::kHalfPi;

// The picture the game's horizontal field of view belongs to: 640 columns shown at 448 rows (the oracle's 597x448 frame is that picture), whose aspect is the reference of the
// horizontal-plus rule: another window keeps the vertical angle and shows more or less width. The GS samples a pixel at its integer coordinate, so the game's picture sits half a column
// of its 640 to the right and half a row of its 448 down of the picture a sample-at-centre rasteriser draws: the projection carries that offset (measured on the oracle's frames: car 8.96
// to 4.92 at 597x448, r4's scene error 6.68 to 2.97; docs/behaviour/render-frontend.md 1).

// The game's sky translation is (0, -height / 32, 0) in the sky programs' raw positions (docs/formats/COURSE_MODEL.md 10); the lift reads those over 16, so in the lifted unit it is this much of the
// height (1 / 512: both are powers of two, so the product is exact).
constexpr float kSkySinkPerHeight = (1.0f / 32.0f) * assets::geometry::kPositionUnit;

// The radical inverse of `index` in `base`: the digits mirrored about the point.
float radicalInverse(std::uint32_t index, std::uint32_t base) {
  float result = 0.0f;
  float fraction = 1.0f / static_cast<float>(base);
  while (index > 0) {
    result += static_cast<float>(index % base) * fraction;
    index /= base;
    fraction /= static_cast<float>(base);
  }
  return result;
}

// The rows of the pose as the columns of the matrix that takes a world vector into the camera's space (the pose is a rotation: its inverse is its transpose).
core::Mat4 rotationToCamera(const core::Mat4& pose) {
  core::Mat4 m = core::identity();
  m.row[0].x = pose.row[0].x;
  m.row[1].x = pose.row[0].y;
  m.row[2].x = pose.row[0].z;
  m.row[0].y = pose.row[1].x;
  m.row[1].y = pose.row[1].y;
  m.row[2].y = pose.row[1].z;
  m.row[0].z = pose.row[2].x;
  m.row[1].z = pose.row[2].y;
  m.row[2].z = pose.row[2].z;
  return m;
}

core::Mat4 projection(const view::CameraFacts& camera, float aspect, float jitterX, float jitterY) {
  const core::SinCos half = core::sinCosOfAngle(0.5f * camera.verticalFieldOfView);
  const float focal = half.cosine / half.sine;  // 1 / tan(half the vertical field of view)
  const core::SinCos halfAcross = core::sinCosOfAngle(0.5f * camera.horizontalFieldOfView);
  const float focalAcross = (halfAcross.cosine / halfAcross.sine) * (kReferenceAspect / aspect);  // the game's, widened or narrowed for the picture's aspect (horizontal-plus)
  const float sampleX = (1.0f / kReferenceColumns) * (kReferenceAspect / aspect);
  const float sampleY = 0.0f - 1.0f / kReferenceRows;
  const float nearPlane = camera.nearDistance;
  const float farPlane = camera.farDistance;
  const float depthScale = nearPlane * farPlane / (farPlane - nearPlane);
  core::Mat4 m{};
  m.row[0] = {focalAcross, 0.0f, 0.0f, 0.0f};
  m.row[1] = {0.0f, kCameraRowOneIsDown ? 0.0f - focal : focal, 0.0f, 0.0f};
  m.row[2] = {jitterX + sampleX, jitterY + sampleY, 0.0f - nearPlane / (farPlane - nearPlane), 1.0f};
  m.row[3] = {0.0f, 0.0f, depthScale, 0.0f};
  return m;
}

}  // namespace

GamePicture gamePictureOf(const view::CameraFacts& camera) {
  const core::SinCos half = core::sinCosOfAngle(0.5f * camera.verticalFieldOfView);
  const core::SinCos halfAcross = core::sinCosOfAngle(0.5f * camera.horizontalFieldOfView);
  GamePicture picture;
  picture.tanDown = half.sine / half.cosine;
  picture.tanAcross = halfAcross.sine / halfAcross.cosine;
  picture.focal = (kReferenceColumns / 2.0f) / picture.tanAcross;
  return picture;
}

Halton halton(std::uint32_t index) { return {radicalInverse(index, 2), radicalInverse(index, 3)}; }

bool validCamera(const view::CameraFacts& camera) {
  return camera.nearDistance > 0.0f && camera.farDistance > camera.nearDistance && camera.verticalFieldOfView > 0.0f && camera.verticalFieldOfView < kPi && camera.horizontalFieldOfView > 0.0f && camera.horizontalFieldOfView < kPi;
}

CameraMatrices cameraMatrices(const view::CameraFacts& camera, float aspect, float jitterX, float jitterY) {
  const core::Mat4 toCamera = rotationToCamera(camera.pose);
  const core::Vec4 eye = camera.pose.row[3];
  const core::Mat4 view = concat(translation(0.0f - eye.x, 0.0f - eye.y, 0.0f - eye.z), toCamera);
  const core::Mat4 proj = projection(camera, aspect, jitterX, jitterY);
  // The sky turns with the camera and sinks as the eye climbs (`kSkySinkPerHeight`; measured on r4: with the unit wrong by 16 the horizons were about 70 lines apart).
  const core::Mat4 skyView = concat(translation(0.0f, 0.0f - eye.y * kSkySinkPerHeight, 0.0f), toCamera);
  return {concat(view, proj), concat(skyView, proj)};
}

core::Mat4 fillMatrix(const ScreenFill& fill) {
  core::Mat4 m = core::identity();
  const float centre = 1.0f - 2.0f * fill.centreLine / static_cast<float>(kGameScreenRows);   // the centre line's y in the clip, before the divide by w
  m.row[0].x = fill.zoom;
  m.row[1].y = fill.zoom;
  m.row[3].y = 0.0f - fill.zoom * centre;   // y' = zoom (y - centre w)
  return m;
}

}  // namespace kamata::render
