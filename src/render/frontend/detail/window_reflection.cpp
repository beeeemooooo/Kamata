#include "render/frontend/detail/window_reflection.h"

#include "core/angle.h"
#include "core/atan.h"
#include "core/square_root.h"

namespace kamata::render::detail {

namespace {

constexpr float kPi = 2.0f * core::kHalfPi;
constexpr float kTwoPi = 4.0f * core::kHalfPi;

float magnitude(float x) { return x < 0.0f ? 0.0f - x : x; }

}  // namespace

GlassShift glassShift(const core::Vec4& eye, const float (&point)[3]) {
  const float dx = point[0] - eye.x;
  const float dy = point[1] - eye.y;
  const float dz = point[2] - eye.z;
  const float ax = magnitude(dx), ay = magnitude(dy);
  float yaw = core::arctangent2Core(ax, dz);
  if (!(dx < 0.0f)) yaw = 0.0f - yaw;
  const float flat = core::squareRoot(dx * dx + dz * dz);
  float pitch = core::arctangent2Core(ay, flat);
  if (dy < 0.0f) pitch = 0.0f - pitch;
  return {yaw / kTwoPi, pitch / kPi};
}

}  // namespace kamata::render::detail
