#include "host/character_skin_data.h"

#include <cmath>
#include <vector>

#include "core/hash.h"
#include "host/character_skin_groups.h"
#include "ui/cinematic/character_skin.h"

namespace kamata::host {
namespace {

template <class T>
std::uint64_t hashOf(const std::vector<T>& values, std::uint64_t seed) {
  return values.empty() ? seed : core::fnv1a64(values.data(), values.size() * sizeof(T), seed);
}

}  // namespace

core::Outcome<render::CharacterSkinData> buildCharacterSkinData(const assets::CinematicCharacter& character, const render::SceneCharacterGeometry& geometry) {
  using Result = core::Outcome<render::CharacterSkinData>;
  if (!geometry.gpuRefusal.empty()) return Result::failure("the GPU may not skin this character: " + geometry.gpuRefusal);
  if (character.parts.size() != render::kCharacterParts || character.extraParts.size() != 1) return Result::failure("the character pack does not hold the 44 parts and the shadow's");
  render::CharacterSkinData data;
  data.slotCount = geometry.slotCount;
  for (std::size_t i = 0; i <= render::kCharacterParts; ++i) {
    const assets::CharacterPart& part = i < render::kCharacterParts ? character.parts[i] : character.extraParts[0];
    render::CharacterSkinPartData& out = data.parts[i];
    out.vertexCount = static_cast<std::uint32_t>(part.positions.size());
    out.restBase = static_cast<std::uint32_t>(data.positions.size());
    out.slotBase = geometry.parts[i].slotBase;
    for (std::size_t v = 0; v < part.positions.size(); ++v) {
      data.positions.push_back(part.positions[v]);
      std::array<std::int16_t, 3> n{};
      for (std::size_t k = 0; k < 3; ++k) n[k] = static_cast<std::int16_t>(std::lrintf(part.normals[v][k] * 4096.0f));   // (the geometry has checked that they are integers over 4,096)
      data.normals.push_back(n);
    }
    out.weightBase = static_cast<std::uint32_t>(data.weights.size());
    out.weightCount = static_cast<std::uint32_t>(part.weights.size());
    data.weights.insert(data.weights.end(), part.weights.begin(), part.weights.end());
    const std::vector<ui::SkinGroup> groups = skinGroupsOf(part);
    out.runFirst = static_cast<std::uint32_t>(data.runs.size());
    ui::forEachSkinRun(groups, part.positions.size(), static_cast<std::uint16_t>(i < render::kCharacterParts ? assets::kCharacterRigidBone : assets::kShadowRigidBone), [&](const ui::SkinRun& run) {
      data.runs.push_back({static_cast<std::uint32_t>(run.begin), static_cast<std::uint32_t>(run.count), run.bone, run.skinned, run.weighted});
    });
    out.runCount = static_cast<std::uint32_t>(data.runs.size()) - out.runFirst;
  }
  data.animations.resize(character.vertexAnimations.size());
  for (std::size_t s = 0; s < character.vertexAnimations.size(); ++s) {
    for (const assets::VertexAnimationPart& entry : character.vertexAnimations[s].parts) {
      if (entry.part >= render::kCharacterParts || entry.vertexCount != data.parts[entry.part].vertexCount) return Result::failure("a vertex animation's part does not have the vertex count of the animation");
      data.animations[s].push_back({entry.part, static_cast<std::uint32_t>(data.positions.size()), entry.frames});
      const std::size_t n = std::size_t{entry.frames} * entry.vertexCount;
      data.positions.insert(data.positions.end(), entry.positions.begin(), entry.positions.begin() + static_cast<std::ptrdiff_t>(n));
      data.normals.insert(data.normals.end(), entry.normals.begin(), entry.normals.begin() + static_cast<std::ptrdiff_t>(n));
    }
  }
  std::uint64_t hash = core::kFnvOffset;
  hash = hashOf(data.positions, hash);
  hash = hashOf(data.normals, hash);
  hash = hashOf(data.weights, hash);
  for (const render::CharacterSkinRun& run : data.runs) {
    const std::uint32_t words[] = {run.begin, run.count, run.bone[0], run.bone[1], run.bone[2], run.bone[3], static_cast<std::uint32_t>(run.skinned), static_cast<std::uint32_t>(run.weighted)};
    hash = core::fnv1a64(words, sizeof words, hash);
  }
  hash = core::fnv1a64(data.parts.data(), sizeof(render::CharacterSkinPartData) * data.parts.size(), hash);
  for (const auto& set : data.animations) {
    const std::uint64_t n = set.size();
    hash = core::fnv1a64(&n, sizeof n, hash);
    hash = hashOf(set, hash);
  }
  data.fingerprint = core::fnv1a64(&data.slotCount, sizeof data.slotCount, hash);
  return Result::success(std::move(data));
}

CharacterSkinSource makeCharacterSkinSource(const assets::CinematicCharacter& character, const render::SceneCharacterGeometry& geometry) {
  CharacterSkinSource source;
  auto data = buildCharacterSkinData(character, geometry);
  if (!data.ok()) {
    source.error = data.error;
    return source;
  }
  source.fingerprint = data.value.fingerprint;
  source.data = std::make_unique<render::CharacterSkinData>(std::move(data.value));
  return source;
}

}  // namespace kamata::host
