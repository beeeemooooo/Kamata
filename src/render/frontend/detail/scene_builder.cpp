#include "render/frontend/detail/scene_builder.h"

namespace kamata::render::detail {

MeshId SceneBuilder::addMesh(SceneMesh mesh) {
  scene_.meshes.push_back(std::move(mesh));
  return MeshId{static_cast<std::uint32_t>(scene_.meshes.size() - 1)};
}

MaterialId SceneBuilder::addMaterial(const Material& material) {
  std::vector<MaterialId>& bucket = byHash_[hashMaterial(material)];
  for (const MaterialId id : bucket) {
    if (scene_.materials[static_cast<std::size_t>(id)] == material) return id;
  }
  scene_.materials.push_back(material);
  const MaterialId id{static_cast<std::uint32_t>(scene_.materials.size() - 1)};
  bucket.push_back(id);
  return id;
}

}  // namespace kamata::render::detail
