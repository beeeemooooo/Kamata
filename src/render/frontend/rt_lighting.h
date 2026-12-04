#pragma once
// RT lighting L2a (docs/status/rt/l2a.md): what the load-time bake of the course's light is given, as plain data made once at race load from the scene and the game's own facts (the executor's bake pass reads it; nothing here
// touches a device). Made only when `RtOptions::rtLighting` is on; with it off none of this exists (rules R-1, R-2). Every number Kamata chose is in `rt_lighting_values.h`.
//
//   - the sun: the game's own light, chosen at load by `chooseRtSun`'s rule over the light of the start line (`chooseRtSunOfLight`), none on a lit (night) course;
//   - the sky: the average colour of the upper half of the game's sky picture;
//   - every street lamp of the game's data (`SceneLamp`, the lit courses' glow points of all blocks, 255 to 508 a course), in a uniform grid so a vertex finds the lamps within reach;
//   - the albedo factor of each material (Kamata's class values, `rtAlbedoFactorOf`; the classes are M0's signals: the compiled-in labels need the disc's release and are merged at L2b).
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "core/vec4.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/rt_course_normals.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render {

struct RtSceneState;

// One node of the course as the game's tunnel table sees it (RT lighting, tunnels): its place and whether the game's reflection mode there is the tunnel's. Made by the race's preparation (host), given to the load's bake.
struct RtTunnelNode {
  float position[3] = {};
  bool tunnel = false;
};

struct RtBakeLamp {
  float position[3] = {};
  float colour[3] = {};   // the lamp's own colour over 255 times `kRtLampStrength`
};

// A uniform grid of cubic cells (`cell` wide) over the lamps' bounding box: `cellStart` (cells + 1 entries, x fastest then y then z) indexes `lampOfCell`, the lamps' indices (into `lamps`) cell by cell, each cell's in the
// lamps' order. A point finds every lamp within `cell` of it in the 3 x 3 x 3 cells around its own.
struct RtLampGrid {
  float origin[3] = {};
  float cell = 1.0f;
  std::uint32_t dim[3] = {1, 1, 1};
  std::vector<std::uint32_t> cellStart;
  std::vector<std::uint32_t> lampOfCell;
  std::vector<RtBakeLamp> lamps;
};

RtLampGrid buildLampGrid(std::span<const RtBakeLamp> lamps, float cell);

// The lamps in the 27 cells around `point`, in cell order (a superset of the lamps within `cell`); appended to `out`.
void lampsAround(const RtLampGrid& grid, const float point[3], std::vector<std::uint32_t>& out);

// Every lamp of the course's blocks, with the exact duplicates (equal position and colour bits, a lamp listed in two blocks) removed, in the first occurrence's order. `raw` (optional) gets the count before.
std::vector<RtBakeLamp> collectStreetLamps(const Scene& scene, std::size_t* raw = nullptr);

// Whether a material is drawn by the RT-lighting course pipeline: a textured, non-billboard, non-decal surface (a decal takes the texel alone; a billboard's `normal` is its corner's offset).
bool rtLitMaterial(const Material& material);

// The mean colour (0 to 1) of a texture's first level, alpha-weighted, from a coarse deterministic sample (at most 64 x 64 texels spread over the picture: no texel of a 4K picture is all read); a cropped texture's rectangle is
// the part its draws use. (0.5, 0.5, 0.5) for a texture with no texels.
std::array<float, 3> meanColourOf(const SceneTexture& texture);

// The average colour (0 to 1) of the upper half of a picture of the scene (a cropped texture's rectangle is placed in the whole picture first); (0.5, 0.5, 0.5) for a picture the scene does not hold.
std::array<float, 3> skyAverageOf(const Scene& scene, TextureId sky);

// The tunnels' light strips as area emitters (L2b): one per triangle of `SceneBlockLamps::strips`, in the strip picture's mean colour times `kRtEmitterStrength`. `grid` holds each triangle's centroid as a point (its colour the
// emitter's; a cell is `kRtEmitterRange`) and `triangles` four float4 per emitter, in the grid's lamp order: the three corners (xyz, w unused) and the colour.
struct RtEmitterSet {
  RtLampGrid grid;
  std::vector<float> triangles;
};

// The blinking strips of the course's blocks as emitters (all on: the bake is static). `material` colours come from the texture of the strip batch's material.
RtEmitterSet collectStripEmitters(const Scene& scene);

struct RtLightingBake {
  bool sunOn = false;
  core::Vec4 sun;                 // unit, towards the sun, in the world
  float sunColour[3] = {};        // the game's light colour (1.0 is its byte 0x80) times `kRtSunStrength`
  float skyColour[3] = {};        // the hemisphere ambient's sky colour: the picture's average times `kRtSkyAmbientStrength`
  RtLampGrid lamps;
  RtEmitterSet emitters;
  std::vector<float> albedoFactor;   // by MaterialId: 0 for a material the course pipeline does not draw
  std::vector<float> bounceAlbedo;   // by MaterialId, 4 floats each (rgb, 0): the texture's mean colour times its class factor, what a bounce off the material keeps (L2b)
  std::vector<std::vector<float>> tunnelOfMesh;   // by `meshes`: the tunnel weight (0 to 1) of every vertex of the mesh (empty: none is in a tunnel)
  std::vector<MeshId> meshes;     // the course's meshes, each once, in the blocks' order: the vertices the bake lights
  std::vector<std::uint32_t> meshVertices;   // each one's vertex count (parallel to `meshes`)
  CourseNormalStats normals;
  std::size_t rawLamps = 0;
  // What the course holds that could be an area emitter in the bake (L2b; the tunnel finding of docs/status/rt/l2a.md): the blinking strips' triangles (the tunnels' light strips: additive textured geometry the frame builder
  // draws, not in the scene's meshes or the ray-traced world) and the glares (a lit course's additive sprites). Counted, not used.
  std::size_t stripTriangles = 0, stripBatches = 0, glares = 0;};

// Makes the bake's input for a race scene: the course's normals (written into `scene`'s vertices: call before the scene is uploaded), the sun at load from `startLight` (none: no sun) unless the course is lit, the sky, the lamps and
// the factors. Seeds `state` with the sun it chose (`sunChosen`, `sunSeeded`), so that the frames' shadow pass uses the same one.
// `textureClasses` (optional, by TextureId: the runtime material table's classes, labels included): the class of each texture; none, or a texture past its end: M0's signals.
std::shared_ptr<const RtLightingBake> makeLightingBake(Scene& scene, const view::LightFacts* startLight, RtSceneState& state, const std::vector<MaterialClass>* textureClasses = nullptr, const std::vector<RtTunnelNode>* tunnelNodes = nullptr);

}  // namespace kamata::render
