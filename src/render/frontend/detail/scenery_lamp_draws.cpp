#include <array>
#include <cstdint>

#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/glow_lamp.h"
#include "render/frontend/lamp_tables.h"

namespace kamata::render::detail {

namespace {

// docs/behaviour/scenery-objects.md 4.3. A lamp of a scenery object is drawn three times, by three calls of the game's glow draw (`0x23B8C8`, `0x23BB80`: the glow is additive).
constexpr int kGlowCalls = 3;
// The lamps' disc centre alpha: the colour word the start function writes beside each lamp's colour (`0x239B20`, the immediate 0x80; the beacon's is the fourth byte of its colour record).
constexpr float kLampDiscAlpha = 128.0f;
// `0x23A968`'s call of the beacon: `0x23BB80(matrix, place, colour, 1, 0x80, 0x50)`; the second set of glows is a plain ring of alpha 0x80 (and no star), both of size 1.5 and then the facing value's.
constexpr std::int32_t kBeaconLevelA = 0x80, kBeaconLevelB = 0x50;
constexpr float kBeaconLargeSize = 1.5f;

// What the gate of a facing lamp leaves for the draw (`0x23B8C8` kind 1, `0x23BB80`): the ring's alpha `trunc((f - least) A)` and the star's `trunc(f^16 B)`; the lamp shows only when `f - least` is not negative.
struct Levels {
  bool shows = false;
  std::int32_t ring = 0, star = 0;
};
Levels scaledLevels(float facing, float least, std::int32_t levelA, std::int32_t levelB) {
  if (!(facing - least >= 0.0f)) return {};
  const float power = sixteenthPower(facing);
  return {true, truncated((facing - least) * static_cast<float>(levelA)), truncated((power < 0.0f ? 0.0f : power) * static_cast<float>(levelB))};
}

core::Status addLamp(EffectGeometry& effects, const Eye& eye, const GlowTables& tables, const core::Mat4& pose, const view::SceneryLampFacts& lamp) {
  std::int32_t ring = lamp.levelA, star = lamp.levelB;
  if (lamp.facing) {
    const Levels levels = scaledLevels(facingOf(eye, pose), kFacingLeast, lamp.levelA, lamp.levelB);
    if (!levels.shows) return core::done();
    ring = levels.ring;
    star = levels.star;
  }
  GlowShape shape;
  for (std::size_t c = 0; c < 3; ++c) shape.discColour[c] = static_cast<float>(lamp.colour[c]) / 255.0f;
  shape.discAlpha = kLampDiscAlpha;
  shape.starAlpha = static_cast<float>(star);
  shape.ringAlpha = static_cast<float>(ring);
  shape.sizeMin = lamp.sizeMin;
  shape.sizeMul = lamp.sizeMul;
  const std::array<float, 3> at = worldOf(pose, lamp.place);
  return addGlow(effects, eye, tables, at, at, shape, kGlowCalls);
}

// `0x23BB80`: the beacon's lamp is the origin of its bone; two sets of glows, the first scaled by the facing value (the ring by `f - 0.8`, the star by its sixteenth power) at size 1.5, the second a plain ring at the size
// of the facing threshold.
core::Status addBeacon(EffectGeometry& effects, const Eye& eye, const GlowTables& tables, const view::SceneryBeaconFacts& beacon) {
  const Levels levels = scaledLevels(facingOf(eye, beacon.world), beacon.facing, kBeaconLevelA, kBeaconLevelB);
  if (!levels.shows) return core::done();
  const core::Vec4& origin = beacon.world.row[3];
  const std::array<float, 3> at = {origin.x, origin.y, origin.z};
  GlowShape shape;
  for (std::size_t c = 0; c < 3; ++c) shape.discColour[c] = static_cast<float>(beacon.colour[c]) / 255.0f;
  shape.discAlpha = static_cast<float>(beacon.colour[3]);
  shape.starAlpha = static_cast<float>(levels.star);
  shape.ringAlpha = static_cast<float>(levels.ring);
  shape.sizeMin = shape.sizeMul = kBeaconLargeSize;
  if (auto s = addGlow(effects, eye, tables, at, at, shape, kGlowCalls); !s.ok()) return s;
  shape.starAlpha = 0.0f;
  shape.ringAlpha = static_cast<float>(kBeaconLevelA);
  shape.sizeMin = shape.sizeMul = beacon.facing;
  return addGlow(effects, eye, tables, at, at, shape, kGlowCalls);
}

}  // namespace

core::Status addSceneryLampDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn) {
  if (!view::isPosed(drawn.camera)) return core::done();
  const view::SceneryFacts& scenery = drawn.scenery;
  bool any = scenery.beacon.lit;
  for (std::size_t i = 0; i < scenery.count; ++i) any = any || scenery.objects[i].lampCount != 0;
  if (!any) return core::done();
  const Eye eye = makeEye(stream, drawn.camera);
  const GlowTables tables = makeGlowTables();
  EffectGeometry& effects = stream.effects;
  const auto firstIndex = static_cast<std::uint32_t>(effects.indices.size());
  for (std::size_t i = 0; i < scenery.count; ++i) {
    const view::SceneryObjectFacts& object = scenery.objects[i];
    for (std::size_t k = 0; k < object.lampCount; ++k) {
      if (auto s = addLamp(effects, eye, tables, object.parts[0], object.lamps[k]); !s.ok()) return s;
    }
  }
  if (scenery.beacon.lit) {
    if (auto s = addBeacon(effects, eye, tables, scenery.beacon); !s.ok()) return s;
  }
  if (effects.indices.size() == firstIndex) return core::done();
  Draw draw;
  draw.mesh = kEffectMesh;
  draw.firstIndex = firstIndex;
  draw.indexCount = static_cast<std::uint32_t>(effects.indices.size()) - firstIndex;
  draw.material = scene.haloMaterial;
  stream.draws[static_cast<std::size_t>(PassKind::LampGlow)].push_back(draw);
  return core::done();
}

}  // namespace kamata::render::detail
