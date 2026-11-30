#include "render/frontend/rt_shadows.h"

#include <algorithm>
#include <cmath>

#include "core/contract.h"
#include "render/frontend/rt_occluder.h"

namespace kamata::render {

namespace {

// Keeps `sun` at the light with the most colour among `count` of `directions`; `best` carries the strength across calls.
void consider(std::uint32_t count, const std::array<core::Vec4, view::kMaxLights>& directions, const std::array<core::Vec4, view::kMaxLights>& colours, float& best, core::Vec4& sun) {
  for (std::uint32_t k = 0; k < std::min<std::uint32_t>(count, view::kMaxLights); ++k) {
    const float strength = colours[k].x + colours[k].y + colours[k].z;
    const float lengthSquared = directions[k].x * directions[k].x + directions[k].y * directions[k].y + directions[k].z * directions[k].z;
    if (lengthSquared < 0.25f) continue;   // (a light of no direction)
    if (strength > best) {
      best = strength;
      const float length = std::sqrt(lengthSquared);
      sun = {directions[k].x / length, directions[k].y / length, directions[k].z / length, 0.0f};
    }
  }
}

}  // namespace

bool chooseRtSun(const CommandStream& stream, core::Vec4& sun) {
  float best = -1.0f;
  consider(stream.frame.lightCount, stream.frame.lightDirection, stream.frame.lightColour, best, sun);
  if (best < 0.0f) {
    for (const LitConstants& lit : stream.constants) consider(lit.lightCount, lit.lightDirection, lit.lightColour, best, sun);
  }
  return best >= 0.0f;
}

bool rtInTunnel(const CommandStream& stream) {
  const std::vector<Draw>& bodies = stream.draws[static_cast<std::size_t>(PassKind::CarBodies)];
  return !bodies.empty() && bodies.front().constants < stream.constants.size() && stream.constants[bodies.front().constants].mode == kTunnelEnvironmentMode;
}

void addRaySunShadows(CommandStream& stream, const RtOptions& options, RtSceneState* state) {
  if (!options.shadows || !stream.rayTracing.on) return;
  if (state == nullptr || state->occluder == nullptr) core::contractViolation("a frame with ray-traced shadows on has no scene state or no course occluder (the scene's load decides them with the options)");
  if (state->litCourse || rtInTunnel(stream)) return;   // (a night variant has no sun; the tunnel's sun does not reach)
  if (!state->sunChosen) {
    if (!chooseRtSun(stream, state->sun)) return;
    state->sunChosen = true;
  }
  const core::Vec4 sun = state->sun;
  stream.rayTracing.sunOn = true;
  stream.rayTracing.sun = sun;
  const float direction[3] = {sun.x, sun.y, sun.z};
  const RtCourseOccluder& occluder = *state->occluder;
  std::vector<Draw>& volumes = stream.draws[static_cast<std::size_t>(PassKind::Shadows)];
  std::uint32_t lastTransform = 0xFFFFFFFFu;   // (a car's volume is several draws of one transform: one ray each)
  bool lastBlocked = false;
  const auto blockedAt = [&](std::uint32_t transform) {
    if (transform != lastTransform) {
      const core::Vec4& place = stream.transforms[transform].world.row[3];
      const float origin[3] = {place.x, place.y - kRtCarCentreLift, place.z};
      lastBlocked = occluder.blocked(origin, direction, kRtSunRayLength);
      lastTransform = transform;
    }
    return lastBlocked;
  };
  std::erase_if(volumes, [&](const Draw& draw) { return !blockedAt(draw.transform); });
}

}  // namespace kamata::render
