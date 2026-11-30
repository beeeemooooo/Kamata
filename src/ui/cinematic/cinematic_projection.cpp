#include "ui/cinematic/cinematic_projection.h"

namespace kamata::ui {
namespace {
constexpr float kScreenCentre = 2048.0f;   // the window's centre in the chip's 12.4 words, in whole units
}  // namespace

core::Mat4 cinematicProjectionMatrix(const CinematicProjection& p) {
  const float span = -p.nearPlane + p.farPlane;
  const float f = (p.farPlane * p.nearPlane * (-p.depthMin + p.depthMax)) / span;
  const float g = ((-p.depthMax) * p.nearPlane + p.depthMin * p.farPlane) / span;
  core::Mat4 m{};
  m.row[0].x = p.lens * p.xScale;
  m.row[1].y = p.lens * p.yScale;
  m.row[2] = {kScreenCentre, kScreenCentre, g, 1.0f};
  m.row[3].z = f;
  return m;
}

}  // namespace kamata::ui
