#include "render/frontend/command_stream.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {

namespace {

using core::mixValue;

std::uint64_t mixVector(std::uint64_t h, const core::Vec4& v) { return mixValue(mixValue(mixValue(mixValue(h, v.x), v.y), v.z), v.w); }

std::uint64_t mixMatrix(std::uint64_t h, const core::Mat4& m) {
  for (const core::Vec4& row : m.row) h = mixVector(h, row);
  return h;
}

static_assert(sizeof(ObjectTransform) == 128);
std::uint64_t mixTransform(std::uint64_t h, const ObjectTransform& transform) {
  const auto& [world, previousWorld] = transform;
  return mixMatrix(mixMatrix(h, world), previousWorld);
}

static_assert(sizeof(LitConstants) == 240);
std::uint64_t mixLitConstants(std::uint64_t h, const LitConstants& e) {
  const auto& [row0, row1, row2, map, mode, decal, skyTexture, stripTexture, lightCount, rtSet, rtOwner, padding, lightDirection, lightColour, ambient] = e;
  h = mixVector(mixVector(mixVector(mixVector(h, row0), row1), row2), map);
  h = mixValue(mixValue(mixValue(mixValue(mixValue(h, mode), decal), skyTexture), stripTexture), lightCount);
  for (int i = 0; i < view::kMaxLights; ++i) h = mixVector(mixVector(h, lightDirection[static_cast<std::size_t>(i)]), lightColour[static_cast<std::size_t>(i)]);
  (void)rtSet, (void)rtOwner, (void)padding;
  return mixVector(h, ambient);
}

static_assert(sizeof(Draw) == 48);
std::uint64_t mixDraw(std::uint64_t h, const Draw& draw) {
  const auto& [mesh, firstIndex, indexCount, material, transform, tint, uvShift, car] = draw;
  h = mixValue(mixValue(mixValue(mixValue(mixValue(h, mesh), firstIndex), indexCount), material), transform);
  h = mixValue(mixValue(mixVector(h, tint), uvShift[0]), uvShift[1]);
  return mixValue(h, car);
}

static_assert(sizeof(SceneVertex) == 60);
std::uint64_t mixCharacter(std::uint64_t h, const CharacterTick& character) {
  // (The stream's hash holds the character as the host made it: a table on the CPU's path, parts and matrices on the GPU's, so the same tick hashes differently by where the host skins it, which is the adapter's check.)
  const auto& [draws, table, written, skinParts, matrices] = character;
  h = mixValue(h, static_cast<std::uint64_t>(table.size()));
  for (const CharacterVertexGpu& v : table) {
    for (const float x : v.world) h = mixValue(h, x);
    for (const float x : v.colour) h = mixValue(h, x);
    for (const float x : v.uv) h = mixValue(h, x);
  }
  h = mixValue(h, static_cast<std::uint64_t>(written.size()));
  for (const CharacterSlotRange& r : written) h = mixValue(mixValue(h, r.first), r.count);
  h = mixValue(h, static_cast<std::uint64_t>(skinParts.size()));
  for (const CharacterSkinPart& p : skinParts) {
    for (const CharacterSource& s : {p.a, p.b}) h = mixValue(mixValue(mixValue(h, static_cast<std::uint64_t>(static_cast<std::int64_t>(s.set))), s.entry), s.frame);
    for (const std::uint32_t w : {p.part, static_cast<std::uint32_t>(p.morph), static_cast<std::uint32_t>(p.shadow), static_cast<std::uint32_t>(p.colour), static_cast<std::uint32_t>(p.environment), static_cast<std::uint32_t>(p.environmentFromSkin)}) h = mixValue(h, w);
    for (const float x : {p.weightA, p.weightB, p.positionScale, p.passWidth, p.passHeight}) h = mixValue(h, x);
  }
  for (const std::vector<core::Mat4>* set : {&matrices.skin, &matrices.light, &matrices.environment, &matrices.flattened}) {
    h = mixValue(h, static_cast<std::uint64_t>(set->size()));
    for (const core::Mat4& m : *set) {
      for (const core::Vec4& row : m.row) {
        for (const float x : {row.x, row.y, row.z, row.w}) h = mixValue(h, x);
      }
    }
  }
  for (const core::Vec4& row : matrices.lightRows.row) {
    for (const float x : {row.x, row.y, row.z, row.w}) h = mixValue(h, x);
  }
  (void)draws;   // (the draws are the Character pass's, hashed with the passes)
  return h;
}

std::uint64_t mixEffects(std::uint64_t h, const EffectGeometry& effects) {
  const auto& [vertices, indices] = effects;
  h = mixValue(h, static_cast<std::uint64_t>(vertices.size()));
  for (const SceneVertex& v : vertices) {
    for (const float x : v.position) h = mixValue(h, x);
    for (const float x : v.normal) h = mixValue(h, x);
    for (const float x : v.colour) h = mixValue(h, x);
    for (const float x : v.uv) h = mixValue(h, x);
    for (const float x : v.colourB) h = mixValue(h, x);
  }
  h = mixValue(h, static_cast<std::uint64_t>(indices.size()));
  for (const std::uint32_t i : indices) h = mixValue(h, i);
  return h;
}

static_assert(sizeof(FrameConstants) == 664);
std::uint64_t mixFrame(std::uint64_t h, const FrameConstants& frame) {
  const auto& [viewProjection, unjittered, previousUnjittered, sky, unjitteredSky, previousUnjitteredSky, cameraPosition, jitter, fog, fogColour, lightCount, lightDirection,
               lightColour, ambient, background, renderWidth, renderHeight, frameIndex, historyValid, billboardAxes, billboardWeight, previousBillboardAxes] = frame;
  h = mixMatrix(mixMatrix(mixMatrix(h, viewProjection), unjittered), previousUnjittered);
  h = mixMatrix(mixMatrix(mixMatrix(h, sky), unjitteredSky), previousUnjitteredSky);
  h = mixVector(mixVector(mixVector(mixVector(h, cameraPosition), jitter), fog), fogColour);
  h = mixValue(h, lightCount);
  for (std::uint32_t i = 0; i < lightCount && i < view::kMaxLights; ++i) h = mixVector(mixVector(h, lightDirection[i]), lightColour[i]);
  h = mixVector(mixVector(h, ambient), background);
  h = mixValue(mixValue(mixValue(mixValue(h, renderWidth), renderHeight), frameIndex), historyValid);
  return mixVector(mixValue(mixVector(h, billboardAxes), billboardWeight), previousBillboardAxes);
}

std::uint64_t mixDepthOfField(std::uint64_t h, const DepthOfField& dof) {
  const auto& [roundTrips, farCount, nearCount, farDepth, nearDepth, farAlpha, nearAlpha, scale] = dof;
  h = mixValue(mixValue(mixValue(h, roundTrips), farCount), nearCount);
  for (std::size_t i = 0; i < kDofBandsPerSide; ++i) h = mixValue(mixValue(mixValue(mixValue(h, farDepth[i]), nearDepth[i]), farAlpha[i]), nearAlpha[i]);
  if (scale != 1.0f) h = mixValue(h, scale);   // (a picture that is not enlarged hashes as before the scale was here)
  return h;
}

// An off grade adds nothing to the hash, so the streams of every race and demo hash as they did before the cinematic's grade (no version moved).
std::uint64_t mixGrade(std::uint64_t h, const ColourGrade& grade) {
  const auto& [on, curve, curveA, curveB, mix, flashAdd, flashMix] = grade;
  if (!on) return h;
  h = mixValue(mixValue(mixValue(mixValue(h, on), curve), curveA), curveB);
  for (const core::Vec4& row : mix) h = mixVector(h, row);
  if (flashAdd != 0.0f || flashMix != 0.0f) h = mixValue(mixValue(h, flashAdd), flashMix);
  return h;
}

// The ray-tracing record is hashed only when it is on, so every stream made with ray tracing off hashes as it did before the record was added (no version moved).
std::uint64_t mixRayTracing(std::uint64_t h, const RayTracingFrame& rayTracing) {
  const auto& [on, instances, shadows, reflections, sunOn, sun, animatedMaterials, lights, objectsLit] = rayTracing;
  h = mixValue(mixValue(h, on), static_cast<std::uint64_t>(instances.size()));
  h = mixValue(mixValue(h, shadows), reflections);
  h = mixValue(h, sunOn);
  if (sunOn) h = mixVector(h, sun);
  if (objectsLit) h = mixValue(h, objectsLit);   // (RT lighting L3: a frame of the other look hashes as before)
  h = mixValue(h, static_cast<std::uint64_t>(lights.size()));
  for (const RtLight& light : lights) {
    const auto& [position, range, direction, cosOuter, colour, cosInner] = light;
    for (const float v : position) h = mixValue(h, v);
    h = mixValue(h, range);
    for (const float v : direction) h = mixValue(h, v);
    h = mixValue(h, cosOuter);
    for (const float v : colour) h = mixValue(h, v);
    h = mixValue(h, cosInner);
  }
  for (const RtInstance& instance : instances) {
    const auto& [kind, object, part, level, world, lit, tints, unique] = instance;
    h = mixValue(mixValue(mixValue(mixValue(h, static_cast<std::uint8_t>(kind)), object), part), level);
    h = mixMatrix(h, world);
    if (reflections) {   // (RT3: only a frame that asks for reflections carries, and so hashes, the hit's light and tints)
      h = mixValue(mixValue(h, lit), unique);
      for (const core::Vec4& tint : tints) h = mixVector(h, tint);
    }
  }
  if (reflections) {
    h = mixValue(h, static_cast<std::uint64_t>(animatedMaterials.size()));
    for (const auto& [base, chosen] : animatedMaterials) h = mixValue(mixValue(h, base), chosen);
  }
  return h;
}

std::uint64_t mixFades(std::uint64_t h, const ScreenFades& fades) {
  const auto& [colour] = fades;
  for (const core::Vec4& fade : colour) h = mixVector(h, fade);
  return h;
}

}  // namespace

std::uint64_t hashCommandStream(const CommandStream& stream) {
  std::uint64_t h = mixValue(core::kFnvOffset, kCommandStreamVersion);
  h = mixFrame(h, stream.frame);
  h = mixValue(h, static_cast<std::uint64_t>(stream.transforms.size()));
  for (const ObjectTransform& transform : stream.transforms) h = mixTransform(h, transform);
  h = mixValue(h, static_cast<std::uint64_t>(stream.constants.size()));
  for (const LitConstants& lit : stream.constants) h = mixLitConstants(h, lit);
  h = mixEffects(h, stream.effects);
  if (!stream.character.table.empty() || !stream.character.skinParts.empty()) h = mixCharacter(h, stream.character);   // a frame with no character hashes as it did before the cinematic's (no version moved)
  for (std::size_t p = 0; p < stream.draws.size(); ++p) {
    const std::vector<Draw>& draws = stream.draws[p];
    if (p == static_cast<std::size_t>(PassKind::Character) && draws.empty()) continue;   // a frame with no character hashes as it did before the cinematic's (no version moved)
    if (p == static_cast<std::size_t>(PassKind::MenuFloor) && draws.empty()) continue;   // a frame with no menu floor (every race's and cinematic's) hashes as it did before the menus' scenes (no version moved)
    if (p == static_cast<std::size_t>(PassKind::TurntableSweep) && draws.empty()) continue;   // nor one with no turntable sweep (every frame but a status report's)
    h = mixValue(h, static_cast<std::uint64_t>(draws.size()));
    for (const Draw& draw : draws) h = mixDraw(h, draw);
  }
  h = mixFades(mixDepthOfField(mixGrade(h, stream.grade), stream.depthOfField), stream.fades);
  h = mixValue(h, hashLayer2d(stream.layer));
  if (!stream.preGradeLayer.quads.empty() || !stream.preGradeLayer.triangles.empty()) h = mixValue(h, hashLayer2d(stream.preGradeLayer));   // a frame with none hashes as it did before the cinematic's effects moved here
  if (stream.mirrored) h = mixValue(h, true);   // the rear mirror's view (parked); a view that is not hashes as before
  if (stream.rayTracing.on) h = mixRayTracing(h, stream.rayTracing);
  if (stream.rayTracing.on && stream.rayTracing.reflections) {   // (RT3: the owner of each draw's constants, which the off path's hash leaves out)
    for (const LitConstants& lit : stream.constants) h = mixValue(h, lit.rtOwner);
  }
  return h;
}

}  // namespace kamata::render
