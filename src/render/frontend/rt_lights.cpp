#include "render/frontend/rt_lights.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "render/frontend/detail/glow_lamp.h"
#include "render/frontend/rt_lighting_values.h"

namespace kamata::render {

namespace {

constexpr float kByte = 1.0f / 255.0f;

// The colour is the light's own times its strength and the bake's exposure: the units of the baked light the lights are added to.
RtLight pointLight(const std::array<float, 3>& at, float range, const float colour[3], float scale) {
  RtLight light;
  for (int k = 0; k < 3; ++k) {
    light.position[k] = at[static_cast<std::size_t>(k)];
    light.colour[k] = colour[k] * scale * kRtBakeExposure;
  }
  light.range = range;
  return light;
}

// The car's headlights: where the game's glow puts them (the second lamp mirrored in x), a spot along the car's forward axis, at the game's level.
void addHeadlights(RayTracingFrame& out, const view::CarFacts& car) {
  if (car.glow.lamps == 0 || car.glow.level == 0) return;
  const core::Vec4& forward = car.pose.row[2];
  const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
  if (!(length > 0.0f)) return;
  const float level = static_cast<float>(std::min<std::uint16_t>(car.glow.level, 255)) * kByte;
  for (std::uint8_t lamp = 0; lamp < car.glow.lamps; ++lamp) {
    std::array<float, 3> local = car.glow.point;
    if (lamp == 1) local[0] = -local[0];
    const float white[3] = {1.0f, 1.0f, 1.0f};
    RtLight light = pointLight(detail::worldOf(car.pose, local), kRtHeadlightRange, white, kRtHeadlightStrength * level);
    light.direction[0] = forward.x / length;
    light.direction[1] = forward.y / length;
    light.direction[2] = forward.z / length;
    light.cosOuter = kRtHeadlightOuterCos;
    light.cosInner = kRtHeadlightInnerCos;
    out.lights.push_back(light);
  }
}

// A rear light for each trail ribbon of the car's channels 1 and 2 that is on: the middle of the ribbon's two end points, in the ribbon's own colour at the game's level of its newest entry.
void addRearLights(RayTracingFrame& out, const SceneCar& sceneCar, const view::CarFacts& car) {
  const view::TrailFacts& trail = car.trail;
  if (!trail.drawn || trail.newest >= view::kTrailEntries) return;
  for (const SceneTrailRibbon& ribbon : sceneCar.trails) {
    if (ribbon.channel == 0 || trail.finished[ribbon.channel] != 0) continue;   // (channel 0 is the headlights' ribbon)
    const float level = static_cast<float>(trail.level[trail.newest][ribbon.channel]) * kByte;
    if (!(level > 0.0f)) continue;
    const std::array<float, 3> middle = {(ribbon.a[0] + ribbon.b[0]) * 0.5f, (ribbon.a[1] + ribbon.b[1]) * 0.5f, (ribbon.a[2] + ribbon.b[2]) * 0.5f};
    const float colour[3] = {static_cast<float>(ribbon.colourA[0]) * kByte, static_cast<float>(ribbon.colourA[1]) * kByte, static_cast<float>(ribbon.colourA[2]) * kByte};
    out.lights.push_back(pointLight(detail::worldOf(car.pose, middle), kRtRearLightRange, colour, kRtRearLightStrength * level));
  }
}

}  // namespace

void addRayLights(RayTracingFrame& out, const Scene& scene, const view::ViewFacts& drawn, float widening) {
  out.lights.reserve(kRtMaxCarLights);   // (a stream that is reused keeps it: no allocation after the first frame)
  for (unsigned i = 0; i < drawn.carCount && i < scene.cars.size(); ++i) {
    const view::CarFacts& car = drawn.cars[i];
    if (!view::carDrawn(car, widening)) continue;
    addHeadlights(out, car);
    addRearLights(out, scene.cars[i], car);
  }
  if (out.lights.size() > kRtMaxCarLights) out.lights.resize(kRtMaxCarLights);
}

}  // namespace kamata::render
