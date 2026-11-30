#include "render/frontend/character_geometry.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "core/float_bits.h"

namespace kamata::render {
namespace {

// Appends the triangles of the strips of `source` over rows from `rowBase` (a strip of n records is n - 2 triangles over consecutive rows).
void appendTriangles(std::vector<std::uint32_t>& indices, const assets::CharacterPart& source, std::uint32_t rowBase) {
  std::uint32_t at = rowBase;
  for (const assets::CharacterStrip& strip : source.strips) {
    const auto n = static_cast<std::uint32_t>(strip.records.size());
    for (std::uint32_t i = 2; i < n; ++i) {
      indices.push_back(at + i - 2);
      indices.push_back(at + i - 1);
      indices.push_back(at + i);
    }
    at += n;
  }
}

// Whether the GPU may skin `part` (why not, else): its normals are integers over 4,096 and its skin groups cover all its vertices.
std::string gpuRefusalOf(const assets::CharacterPart& part, std::size_t index) {
  for (const auto& normal : part.normals) {
    for (const float k : normal) {
      if (static_cast<float>(std::lrintf(k * 4096.0f)) / 4096.0f != k) return "the normals of part " + std::to_string(index) + " are not integers over 4,096";
    }
  }
  std::uint64_t covered = 0;
  for (const assets::CharacterSkinGroup& g : part.groups) covered += g.vertexCount;
  if (!part.groups.empty() && covered < part.positions.size()) return "the skin groups of part " + std::to_string(index) + " leave vertices uncovered (weight zero: w is zero and the CPU's 0 x infinity is a NaN of the hardware's own bits)";
  if (!part.groups.empty() && part.weights.size() < covered) return "the weights of part " + std::to_string(index) + " are fewer than the vertices its skin groups cover";
  return {};
}

}  // namespace

core::Outcome<BuiltCharacter> buildCharacterGeometry(const assets::CinematicCharacter& character, const assets::CinematicCharacterDraw& draw) {
  using Result = core::Outcome<BuiltCharacter>;
  if (character.parts.size() != kCharacterParts || character.extraParts.size() != 1 || draw.parts.size() < kCharacterParts) return Result::failure("the character does not hold the 44 parts, the shadow's and their draw records");
  BuiltCharacter built;
  SceneMesh& mesh = built.mesh;
  SceneCharacterGeometry& g = built.geometry;
  const auto partOf = [&](std::size_t i) -> const assets::CharacterPart& { return i < kCharacterParts ? character.parts[i] : character.extraParts[0]; };
  // The slots, and whether the GPU may skin the parts.
  for (std::size_t i = 0; i <= kCharacterParts; ++i) {
    const assets::CharacterPart& part = partOf(i);
    g.parts[i].slotBase = g.slotCount;
    g.parts[i].slotCount = static_cast<std::uint32_t>(part.positions.size());
    g.slotCount += g.parts[i].slotCount;
    if (g.gpuRefusal.empty()) g.gpuRefusal = gpuRefusalOf(part, i);
  }
  // The rows and the indices: each part's own pass, its reflection pass, then the shadow.
  for (std::size_t i = 0; i < kCharacterParts; ++i) {
    const assets::CharacterPart& part = character.parts[i];
    const assets::CharacterPartDraw& partDraw = draw.parts[i];
    const float width = static_cast<float>(std::max(partDraw.width, 1u)) * 16.0f, height = static_cast<float>(std::max(partDraw.height, 1u)) * 16.0f;   // the table's 12.4 fixed point over the texture's size
    const auto rowBase = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const assets::CharacterStrip& strip : part.strips) {
      for (const assets::CharacterStripRecord& r : strip.records) {
        if (r.position != r.normal || r.position >= part.positions.size()) return Result::failure("a record of part " + std::to_string(i) + " names a vertex for its position and another for its normal: the character's table has one slot for both");
        SceneVertex row;
        setCharacterSlot(row, g.parts[i].slotBase + r.position, kCharacterRowColour);
        row.uv[0] = static_cast<float>(static_cast<std::int32_t>(part.texcoords[r.texcoord][0])) / width;
        row.uv[1] = static_cast<float>(static_cast<std::int32_t>(part.texcoords[r.texcoord][1])) / height;
        mesh.vertices.push_back(row);
      }
    }
    g.parts[i].ownFirstIndex = static_cast<std::uint32_t>(mesh.indices.size());
    appendTriangles(mesh.indices, part, rowBase);
    g.parts[i].ownIndexCount = static_cast<std::uint32_t>(mesh.indices.size()) - g.parts[i].ownFirstIndex;
    if (!partDraw.environment.present) continue;
    const assets::CharacterExtraPass& pass = partDraw.environment;
    if (g.gpuRefusal.empty() && (!core::isPowerOfTwo(pass.width) || !core::isPowerOfTwo(pass.height))) g.gpuRefusal = "the reflection picture of part " + std::to_string(i) + " is " + std::to_string(pass.width) + " x " + std::to_string(pass.height) + ", not a power of two in both sizes";
    const std::array<float, 4> constant = characterColourOf({pass.mode.colour[0], pass.mode.colour[1], pass.mode.colour[2], pass.mode.colour[3]});
    const auto environmentRows = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const assets::CharacterStrip& strip : part.strips) {
      for (const assets::CharacterStripRecord& r : strip.records) {
        SceneVertex row;
        setCharacterSlot(row, g.parts[i].slotBase + r.position, kCharacterRowUv);
        for (std::size_t k = 0; k < 4; ++k) row.colour[k] = constant[k];
        mesh.vertices.push_back(row);
      }
    }
    g.parts[i].environmentFirstIndex = static_cast<std::uint32_t>(mesh.indices.size());
    appendTriangles(mesh.indices, part, environmentRows);
    g.parts[i].environmentIndexCount = static_cast<std::uint32_t>(mesh.indices.size()) - g.parts[i].environmentFirstIndex;
  }
  {
    const assets::CharacterPart& part = character.extraParts[0];
    const std::array<float, 4> constant = characterColourOf({0, 0, 0, 0x50});   // the shadow's constant vertex colour
    const auto rowBase = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const assets::CharacterStrip& strip : part.strips) {
      for (const assets::CharacterStripRecord& r : strip.records) {
        if (r.position >= part.positions.size()) return Result::failure("a record of the shadow names a vertex it does not have");
        SceneVertex row;
        setCharacterSlot(row, g.parts[kCharacterParts].slotBase + r.position, 0);
        for (std::size_t k = 0; k < 4; ++k) row.colour[k] = constant[k];
        mesh.vertices.push_back(row);
      }
    }
    g.parts[kCharacterParts].ownFirstIndex = static_cast<std::uint32_t>(mesh.indices.size());
    appendTriangles(mesh.indices, part, rowBase);
    g.parts[kCharacterParts].ownIndexCount = static_cast<std::uint32_t>(mesh.indices.size()) - g.parts[kCharacterParts].ownFirstIndex;
  }
  return Result::success(std::move(built));
}

}  // namespace kamata::render
