#include "ui/cinematic/cinematic_camera.h"

#include "core/atan.h"
#include "core/vec4.h"

namespace kamata::ui {
namespace {

constexpr float kHalfFieldLines = 112.0f;    // as the race's view adapter: the picture's half height in lines
constexpr float kHalfFieldColumns = 320.0f;  // and its half width in columns

core::Vec4 point(const std::array<float, 3>& p) { return {p[0], p[1], p[2], 1.0f}; }

}  // namespace

view::CameraFacts cinematicCameraFacts(const CinematicCameraRow& row, const CinematicConstants& constants) {
  const core::Vec4 eye = point(row.eye);
  const core::Vec4 direction = core::subtract(point(row.target), eye);
  const core::Vec4 up = core::subtract(eye, point(row.reference));
  const core::Vec4 z = core::normalize(direction);
  const core::Vec4 x = core::normalize(core::crossProduct(up, direction));
  const core::Vec4 y = core::crossProduct(z, x);
  view::CameraFacts out;
  out.pose.row[0] = {x.x, x.y, x.z, 0.0f};
  out.pose.row[1] = {y.x, y.y, y.z, 0.0f};
  out.pose.row[2] = {z.x, z.y, z.z, 0.0f};
  out.pose.row[3] = {eye.x, eye.y, eye.z, 1.0f};
  out.verticalFieldOfView = 2.0f * core::arctangent(kHalfFieldLines / (constants.projectionYScale * row.lens));
  out.horizontalFieldOfView = 2.0f * core::arctangent(kHalfFieldColumns / (constants.projectionXScale * row.lens));
  out.nearDistance = constants.nearDistance;
  out.farDistance = constants.farDistance;
  return out;
}

float cinematicHeading(const CinematicCameraRow& row) {
  return core::arctangent2(row.target[0] - row.eye[0], row.target[2] - row.eye[2], core::MathLibraryMode::Xopen).value;
}

}  // namespace kamata::ui
