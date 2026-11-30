#pragma once
// Appending one item of a mesh to a pass as a draw (internal to the frontend): the one place a `Draw` is made from the scene's tables.
#include "core/vec4.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// The cars' parts are textured by their paint and the scenery objects' by their type's picture, so both are drawn untinted but for the blocks that take a colour from a table (car_draws.cpp): the tint of a draw that has none.
inline constexpr core::Vec4 kUntinted = {1.0f, 1.0f, 1.0f, 1.0f};

// Adds a transform (this frame's world matrix and the last frame's) and returns its index.
inline std::uint32_t pushTransform(CommandStream& stream, const core::Mat4& world, const core::Mat4& previousWorld) {
  stream.transforms.push_back({world, previousWorld});
  return static_cast<std::uint32_t>(stream.transforms.size() - 1);
}

// The unit a table colour's byte is read in: over 128 for a textured surface, over 255 for an untextured one (the original's vertex colour units, docs/behaviour/car-draw-passes.md 2).
inline float tableColourUnit(const Scene& scene, const MeshItem& item) { return scene.materials[static_cast<std::size_t>(item.material)].texture != kNoTexture ? 128.0f : 255.0f; }

// The item as this frame draws it: with the material of the animated patches' chains the facts name (`SceneAnimation`), the item itself when its picture is no patch's.
inline MeshItem animatedItem(const Scene& scene, const view::PropFacts& props, const MeshItem& item) {
  if (scene.animation.empty()) return item;
  MeshItem shown = item;
  shown.material = scene.animation.choose(item.material, props.smallFrame, props.bigPicture);
  return shown;
}

inline void appendDraw(CommandStream& stream, PassKind pass, const MeshDraws& mesh, const MeshItem& item, std::uint32_t transform, const core::Vec4& tint, std::uint32_t constants = 0, float uvShiftS = 0.0f, float uvShiftT = 0.0f) {
  Draw draw;
  draw.mesh = mesh.mesh;
  draw.firstIndex = item.firstIndex;
  draw.indexCount = item.indexCount;
  draw.material = item.material;
  draw.transform = transform;
  draw.tint = tint;
  draw.constants = constants;
  draw.uvShift[0] = uvShiftS;
  draw.uvShift[1] = uvShiftT;
  stream.draws[static_cast<std::size_t>(pass)].push_back(draw);
}

}  // namespace kamata::render::detail
