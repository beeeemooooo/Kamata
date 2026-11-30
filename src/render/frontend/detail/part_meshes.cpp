#include "render/frontend/detail/part_meshes.h"

#include <algorithm>
#include <cassert>
#include <string>
#include <utility>

#include "view/view_facts.h"

namespace kamata::render::detail {

namespace geo = assets::geometry;

bool hasNormal(std::uint8_t type) { return type == 2 || (type >= 4 && type <= 9); }

MeshId addPartMesh(SceneBuilder& builder, const geo::CarPart& part) {
  SceneMesh mesh;
  mesh.vertices.reserve(part.mesh.vertices.size());
  for (const geo::CarVertex& v : part.mesh.vertices) {
    SceneVertex vertex;
    std::copy(v.position, v.position + 3, vertex.position);
    std::copy(v.normal, v.normal + 3, vertex.normal);
    std::copy(v.colour, v.colour + 4, vertex.colour);
    std::copy(v.uv, v.uv + 2, vertex.uv);
    mesh.vertices.push_back(vertex);
  }
  mesh.indices = part.mesh.indices;
  return builder.addMesh(std::move(mesh));
}

core::Outcome<MeshDraws> partDraws(SceneBuilder& builder, MeshId mesh, const geo::CarPart& part, const std::vector<TextureId>& textures, ModelPass pass) {
  using Result = core::Outcome<MeshDraws>;
  MeshDraws draws;
  draws.mesh = mesh;
  for (std::size_t r = 0; r < part.mesh.ranges.size(); ++r) {
    const geo::CarRange& range = part.mesh.ranges[r];
    const CarSurface surface{textures[r], hasNormal(range.blockType), geo::takesTableColour(range.blockType)};
    assert(!surface.paintColour || (range.blockType >= view::kFirstTableType && range.blockType < view::kFirstTableType + view::kTableTypes));   // the table holds the types 10 to 16 (`takesTableColour`)
    const std::uint8_t tableType = surface.paintColour ? range.blockType : std::uint8_t{0};   // `paintColour` and a table type are one fact: the draw takes its colour from the car's table
    const core::Outcome<Material> material = convertCarMaterial(range.draw.material, surface, pass);
    if (!material.ok()) return Result::failure("range " + std::to_string(r) + " (block type " + std::to_string(range.blockType) + "): " + material.error);
    appendMerged(draws, {range.draw.firstIndex, range.draw.indexCount, builder.addMaterial(material.value), tableType});
  }
  return Result::success(std::move(draws));
}

core::Outcome<MeshDraws> environmentDraws(SceneBuilder& builder, MeshId mesh, const geo::CarPart& part, ModelPass pass) { return environmentDrawsAtStrength(builder, mesh, part, pass, kWholeReflection); }

core::Outcome<MeshDraws> environmentDrawsAtStrength(SceneBuilder& builder, MeshId mesh, const geo::CarPart& part, ModelPass pass, std::uint8_t strength) {
  using Result = core::Outcome<MeshDraws>;
  MeshDraws draws;
  draws.mesh = mesh;
  if (strength == 0) return Result::success(std::move(draws));
  for (const geo::CarRange& range : part.mesh.ranges) {
    if (!geo::hasEnvironmentPass(range.blockType)) continue;
    const core::Outcome<Material> made = convertCarMaterial(range.draw.material, {kNoTexture, true, false}, pass);
    if (!made.ok()) return Result::failure("environment pass, block type " + std::to_string(range.blockType) + ": " + made.error);
    Material material = made.value;
    material.frontOnly = range.blockType <= 7;
    if (material.state.output.blend.factor == BlendFactor::Fixed) material.state.output.blend.fixed = strength;   // the added passes (the wheel set's weighs by the destination's alpha and keeps its own)
    appendMerged(draws, {range.draw.firstIndex, range.draw.indexCount, builder.addMaterial(material)});
  }
  return Result::success(std::move(draws));
}

MeshDraws sweepDraws(MeshId mesh, const geo::CarPart& part, MaterialId material) {
  constexpr std::uint8_t kFirstSweptType = 3, kLastSweptType = 9;   // `0x2247C8`'s switch: 3, 4 to 9 run the program 0x60; 1, 2 and 10 to 16 are stepped over
  MeshDraws draws;
  draws.mesh = mesh;
  for (const geo::CarRange& range : part.mesh.ranges) {
    if (range.blockType < kFirstSweptType || range.blockType > kLastSweptType) continue;
    appendMerged(draws, {range.draw.firstIndex, range.draw.indexCount, material});
  }
  return draws;
}

}  // namespace kamata::render::detail
