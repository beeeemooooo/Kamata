#include "render/frontend/rt_shadows.h"

#include <algorithm>
#include <cmath>

#include "core/contract.h"
#include "render/frontend/rt_lighting.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_occluder.h"

namespace kamata::render {

namespace {

// Keeps `sun` at the light with the most colour among `count` of `directions`; `best` carries the strength across calls.
void consider(std::uint32_t count, const std::array<core::Vec4, view::kMaxLights>& directions, const std::array<core::Vec4, view::kMaxLights>& colours, float& best, core::Vec4& sun, core::Vec4* sunColour) {
  for (std::uint32_t k = 0; k < std::min<std::uint32_t>(count, view::kMaxLights); ++k) {
    const float strength = colours[k].x + colours[k].y + colours[k].z;
    const float lengthSquared = directions[k].x * directions[k].x + directions[k].y * directions[k].y + directions[k].z * directions[k].z;
    if (lengthSquared < 0.25f) continue;   // (a light of no direction)
    if (strength > best) {
      best = strength;
      const float length = std::sqrt(lengthSquared);
      sun = {directions[k].x / length, directions[k].y / length, directions[k].z / length, 0.0f};
      if (sunColour != nullptr) *sunColour = {colours[k].x, colours[k].y, colours[k].z, 0.0f};
    }
  }
}

}  // namespace

bool chooseRtSun(const CommandStream& stream, core::Vec4& sun, core::Vec4* sunColour) {
  float best = -1.0f;
  consider(stream.frame.lightCount, stream.frame.lightDirection, stream.frame.lightColour, best, sun, sunColour);
  if (best < 0.0f) {
    for (const LitConstants& lit : stream.constants) consider(lit.lightCount, lit.lightDirection, lit.lightColour, best, sun, sunColour);
  }
  return best >= 0.0f;
}

bool chooseRtSunOfLight(const view::LightFacts& light, core::Vec4& sun, core::Vec4* sunColour) {
  // The frame's light as `buildFrame` makes it from a viewer's light facts (`fillLight`): the facts' own lights, or the default light when there are none.
  std::array<core::Vec4, view::kMaxLights> directions{}, colours{};
  std::uint32_t count = light.count;
  if (count == 0) {
    count = 1;
    directions[0] = core::normalize(kFrameDefaultLightDirection);
    colours[0] = {kFrameDefaultLightLevel, kFrameDefaultLightLevel, kFrameDefaultLightLevel, 0.0f};
  } else {
    for (std::uint32_t i = 0; i < count && i < view::kMaxLights; ++i) {
      directions[i] = light.directional[i].direction;
      colours[i] = {light.directional[i].colour.red, light.directional[i].colour.green, light.directional[i].colour.blue, 0.0f};
    }
  }
  float best = -1.0f;
  consider(count, directions, colours, best, sun, sunColour);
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
  if (state->sunSeeded && !state->firstFrameSunKnown) {   // (RT lighting: the sun was derived at load; what the first frame outside a tunnel chooses is kept, to check it)
    state->firstFrameSunKnown = chooseRtSun(stream, state->firstFrameSun);
  }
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

void addRtObjectLight(CommandStream& stream, const RtOptions& options) {
  if (!options.rtLighting || !options.bake || !stream.rayTracing.on) return;
  stream.rayTracing.objectsLit = true;
  const bool sun = stream.rayTracing.sunOn;
  const core::Vec4 direction = stream.rayTracing.sun;
  const core::Vec4 colour = {options.bake->sunColour[0] * kRtBakeExposure, options.bake->sunColour[1] * kRtBakeExposure, options.bake->sunColour[2] * kRtBakeExposure, 0.0f};
  for (LitConstants& lit : stream.constants) {
    const bool isCar = rtOwnerKind(lit.rtOwner) == RtKind::Car;
    lit.lightCount = sun ? 1u : 0u;
    lit.lightDirection = {};
    lit.lightColour = {};
    if (sun) {
      lit.lightDirection[0] = direction;
      lit.lightColour[0] = colour;
      if (isCar) {   // (a car's sun: `kRtCarSunScale`)
        lit.lightColour[0] = {colour.x * kRtCarSunScale, colour.y * kRtCarSunScale, colour.z * kRtCarSunScale, 0.0f};
      }
    }
    lit.ambient = {kRtObjectHitAmbient, kRtObjectHitAmbient, kRtObjectHitAmbient, isCar ? kRtCarReflectionScale : kRtObjectReflectionScale};   // (the object shader reads only the w, the environment pass's reflection weight; a mirror ray's hit on an object reads the grey)
  }
}

}  // namespace kamata::render
