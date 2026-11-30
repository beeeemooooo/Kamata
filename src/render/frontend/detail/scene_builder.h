#pragma once
// The scene's tables while they are being made: meshes and interned materials get their ids in the order they are added, which is the order
// the preparation walks the data in (internal to the frontend).
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render::detail {

// Adds `item` to the draws of a mesh, joining it to the last one when they use one material and the indices run on (a window's redraw is never joined: its shift is its own).
inline void appendMerged(MeshDraws& draws, const MeshItem& item) {
  if (!draws.items.empty() && !item.glass && !draws.items.back().glass && draws.items.back().material == item.material && draws.items.back().tableType == item.tableType && draws.items.back().firstIndex + draws.items.back().indexCount == item.firstIndex) {
    draws.items.back().indexCount += item.indexCount;
  } else {
    draws.items.push_back(item);
  }
}

class SceneBuilder {
 public:
  MeshId addMesh(SceneMesh mesh);
  // The id of a material equal to `material`: the first one added, or a new one.
  MaterialId addMaterial(const Material& material);
  Scene& scene() { return scene_; }
  Scene take() { return std::move(scene_); }

 private:
  Scene scene_;
  std::unordered_map<std::uint64_t, std::vector<MaterialId>> byHash_;  // only looked up by key, never iterated
};

}  // namespace kamata::render::detail
