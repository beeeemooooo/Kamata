#include "render/frontend/detail/scene_parts.h"

#include "render/frontend/pass_behaviour.h"

namespace kamata::render::detail {

namespace {

// A smoke sprite's material: the picture sampled bilinear (the sprites' TEX1), the mask clamped (it is one sprite's picture) and the layers repeating (their offsets scroll them), the state of the
// sprite's pass (pass_behaviour.h) and the texture's alpha read (the mask's is what the sprite writes). No fog: the particle sprites are not fogged (PRIM 0x356).
Material smokeMaterial(TextureId texture, bool layer) {
  Material m;
  m.texture = texture;
  m.magnify = Filter::Linear;
  m.minify = Filter::Linear;
  m.wrapU = m.wrapV = layer ? Wrap::Repeat : Wrap::Clamp;
  OutputState& output = m.state.output;
  output.blend = layer ? behaviour::kSmokeLayerBlend : behaviour::kAdditive;
  output.alphaTest = layer ? behaviour::kSmokeLayerTest : behaviour::kSmokeMaskTest;
  output.depth = {Compare::Greater, false};
  output.write = {true, !layer, false};
  m.state.shade.textureAlpha = !layer;
  return m;
}

// The trail ribbons' material: no texture, the vertex colour is the byte as it is (units of 255) and the vertex alpha the ribbon's, added to the picture; depth tested, not written. No fog (PRIM 0x24C).
Material trailMaterial() {
  Material m;
  m.texture = kNoTexture;
  OutputState& output = m.state.output;
  output.blend = behaviour::kAdditive;
  output.alphaTest = behaviour::kTrailTest;
  output.depth = {Compare::GreaterEqual, false};
  output.write = {true, true, false};
  m.state.shade.vertexColour = VertexColourUnit::Over255;
  return m;
}

// The sparks' line material (the draw `0x2A2EF0`, docs/behaviour/render-sparks.md 4): untextured, the vertex colour the byte as it is and the alpha added to the picture (ALPHA 0x48: Cs As + Cd); the alpha test is off
// and the depth test greater (TEST 0x70000) with no depth written. No fog.
Material sparkMaterial() {
  Material m;
  m.texture = kNoTexture;
  OutputState& output = m.state.output;
  output.blend = behaviour::kAdditive;
  output.alphaTest = behaviour::kSparkTest;
  output.depth = {Compare::Greater, false};
  output.write = {true, true, false};
  m.state.shade.vertexColour = VertexColourUnit::Over255;
  return m;
}

}  // namespace

void addEffects(SceneBuilder& builder, const assets::RenderAssets& assets) {
  Scene& scene = builder.scene();
  const auto first = static_cast<std::uint32_t>(scene.textures.size());
  for (const assets::RenderTexture* picture : {&assets.smoke.mask, &assets.smoke.layerOne, &assets.smoke.layerTwo}) scene.textures.push_back(toSceneTexture(*picture));
  scene.smoke.mask = builder.addMaterial(smokeMaterial(TextureId{first}, false));
  scene.smoke.layerOne = builder.addMaterial(smokeMaterial(TextureId{first + 1}, true));
  scene.smoke.layerTwo = builder.addMaterial(smokeMaterial(TextureId{first + 2}, true));
  scene.haloMaterial = builder.addMaterial(Material{});   // the course glow's draws name it; the halo shader and the pipeline of its pass read none of it
  scene.trails.material = builder.addMaterial(trailMaterial());
  scene.sparks.material = builder.addMaterial(sparkMaterial());
  const assets::EffectWords& words = assets.effects;
  scene.effects = {.launch = {.sidewaysDivisor = words.sparkSidewaysDivisor, .verticalDivisor = words.sparkVerticalDivisor, .verticalOffset = words.sparkVerticalOffset},
                   .gravity = words.sparkGravity,
                   .velocityFloor = words.sparkVelocityFloor,
                   .referenceFocal = words.referenceFocal};
}

}  // namespace kamata::render::detail
