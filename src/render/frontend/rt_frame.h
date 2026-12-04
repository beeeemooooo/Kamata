#pragma once
// The ray-tracing facts of a frame (K9 RT1, docs/status/k9/rt1.md): what the top-level acceleration structure is built from, as plain data in the command stream, and the geometry the bottom-level structures are
// built from, as a table of the scene. Both are made from the scene's facts and the scene, not from the frame's draws: an object that is off the screen (a car behind the camera, a prop beside the road) is in
// the list, because it still casts a shadow and shows in a reflection. Nothing here is made, hashed or built unless ray tracing is on (`RtOptions::enabled`).
//
// An **object** here is what one instance of the top-level structure is: a car's frame (the body, each wheel, each fixed piece, each hinged piece: the draws of one frame in the bodies, glass, environment and shadow passes are
// one object), one part of a prop, one part of a scenery object, or the course. The order of a frame's instances is fixed: the course, the cars by index and frame slot, the props by place, the scenery objects by slot and part.
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "core/status.h"
#include "core/vec4.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/rt_record.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render {

struct RtTunnelNode;   // (rt_lighting.h)

struct CommandStream;

// ---- the geometry of the structures -------------------------------------------------------------------------------------------------

// A range of triangles of a scene mesh that is a geometry of a bottom-level structure. `opaque` false: the range is alpha tested (the ray query decides).
struct RtGeometry {
  MeshId mesh{};
  std::uint32_t firstIndex = 0;     // in the mesh
  std::uint32_t indexCount = 0;
  std::uint32_t vertexCount = 0;    // the mesh's vertices (`GpuScene::meshes` holds none)
  bool opaque = true;
  bool operator==(const RtGeometry&) const = default;
};

// One bottom-level structure: the ranges it holds. Models share them: two cars of one model name the same structure.
struct RtStructure {
  std::vector<RtGeometry> geometries;
};

// A use of a structure: the material of each of its geometries differs from one car (one set of pictures) to another, so a variant is a structure and a run of material rows. `firstRow` is its geometries' rows in
// `RtGeometryTable::rows`, one per geometry in the structure's order; it is the value an instance's id carries, so that a hit reads row `firstRow + GeometryIndex`.
struct RtVariant {
  std::uint32_t structure = 0;
  std::uint32_t firstRow = 0;
};

// What a hit shader needs of a geometry beyond the structure itself: the mesh and range (the executor turns them into `baseVertex` and the absolute first index) and the material.
struct RtRow {
  MeshId mesh{};
  std::uint32_t firstIndex = 0;   // in the mesh
  MaterialId material{};
  std::uint8_t tableType = 0;     // RT3: the item's `MeshItem::tableType` (a car's or a prop's table colour the hit's tint comes from; 0: none)
};

// What of the scene is a geometry of the ray-traced world: the course's opaque and alpha-tested surfaces as one structure; a car's, a prop's and a scenery object's parts as a structure per frame or part. Left out: the billboards
// (the roadside trees are expanded in the vertex shader), the glass's redraws, the blended surfaces of the course, the passes of effects, the environment pieces and glass of a car, a wheel's hub-face stand-in, the
// character. Plain data, made once at load from the scene.
class RtTableBuilder;
class RtGeometryTable {
 public:
  std::vector<RtStructure> structures;
  std::vector<RtVariant> variants;
  std::vector<RtRow> rows;
  std::uint32_t maxInstances = 0;   // the room of the top-level structure: the most instances any frame the scene's facts can make holds, so that the structure is made once

  // The variant a (kind, object, part, level) names; none when it has no geometry (a part of nothing, a car the scene does not hold).
  std::optional<std::uint32_t> variantOf(RtKind kind, std::uint16_t object, std::uint16_t part, std::uint8_t level) const;

 private:
  friend class RtTableBuilder;   // (rt_geometry.cpp: the one that fills the table)
  std::map<std::uint64_t, std::uint32_t> variantByKey_;   // what `variantOf` reads
};

// Builds the table of `scene` with structures for the first `carLevels` levels of its cars (at least 1). A scene with no course geometry has no variants.
RtGeometryTable buildRtGeometry(const Scene& scene, unsigned carLevels);

// Whether a car's part is geometry of the ray-traced world: the bodies (a wheel's tread and rim, not its hub-face stand-in, which the picture's angle chooses), not the window glass proper and not the environment piece.
inline bool rtIncludesCarPart(const SceneCarPart& part) {
  return part.pass == SceneCarPartPass::Bodies && part.kind != SceneCarPartKind::HubFace && part.kind != SceneCarPartKind::EnvironmentPiece;
}

// The mask bit of an instance's kind (what a ray's mask selects: the course, the cars, the props, the scenery): the shadow rule "the first hit decides" and the reflection rays choose by it.
constexpr std::uint8_t rtMaskOf(RtKind kind) { return static_cast<std::uint8_t>(1u << static_cast<unsigned>(kind)); }

// ---- reflections' texture levels (RT3) -----------------------------------------------------------------------------------------------

// Gives every texture of the scene that has one level (the course's pictures are mostly not mipmapped: the game samples them point-filtered at their finest) the rest of its chain down to one texel, a box filter of the
// level above (colour weighted by alpha), so that a mirror ray's hit reads the level its footprint asks for instead of a speckle of fine texels. The draws are not affected: a material that is not mipmapped reads level 0
// whatever the texture holds. Called once, when the load has chosen ray-traced reflections, before the scene is uploaded (the texels are still in the scene). Returns the bytes added.
std::uint64_t addReflectionMips(Scene& scene);

// ---- the frame's instances ----------------------------------------------------------------------------------------------------------

// ---- the one decision per scene load ------------------------------------------------------------------------------------------------

// The options a scene is loaded with, decided once, by the race scene's load: on only when a ray-tracing setting is on, the scene has a course to trace (a menu's or the title's has none) and the device can ray query. The result goes
// to both halves, `StagedScene` / `Executor::enableRayTracing` (the structures) and `FrameInputs::rayTracing` (the record), so they cannot disagree. `downgrade` is set (a line for the log) only when the player asked and the device cannot.
struct RtChoice {
  RtOptions options;
  std::shared_ptr<const RtGeometryTable> table;   // the scene's ray-tracing geometry table (one level of cars), for the GPU side to use instead of making it again
  RtSceneState state;   // the frames' (RT2): the occluder (when shadows are on) and whether the course is lit; the sun is chosen by the first frames
  std::uint64_t reflectionMipBytes = 0;   // what the decision added to the scene's pictures (0: none; reflections on makes them here, `addReflectionMips`, so every path that decides has them before it uploads the scene)
  const char* downgrade = nullptr;
};
// Decides, and with reflections on makes the scene's mip levels (so the scene is not const; call it before the scene is uploaded).
// With ray-traced lighting on (`RtOptions::rtLighting`) it also makes the bake's input (`RtChoice::options.bake`, rt_lighting.h): the course's normals are written into `scene`, the sun is derived from `startLight` (the viewer's
// light at the start line; none: no sun) and seeded into `state`.
// `textureClasses` (RT lighting, optional): the class of each texture of the scene (the runtime material table's), for the albedo factors; none: M0's signals alone.
RtChoice chooseRayTracing(const Settings& settings, Scene& scene, bool deviceHasRayQuery, const view::LightFacts* startLight = nullptr, const std::vector<MaterialClass>* textureClasses = nullptr, const std::vector<RtTunnelNode>* tunnelNodes = nullptr);

// Appends the frame's instances to `out` in the fixed order. `drawn` is the interpolated facts the frame draws (`buildFrame`): every car of the race, every prop whose part the props' state names, every scenery object.
// Fails for a car or scenery object the scene does not hold (as the draws do).
core::Status addRayTracingInstances(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const RtOptions& options);

}  // namespace kamata::render
