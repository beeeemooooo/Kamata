#include "render/pass_names.h"
#include "render/execute/executor.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <cstddef>
#include <functional>
#include <optional>
#include <cstring>
#include <string>
#include <vector>

#include "core/contract.h"
#include "render/execute/background_fill.h"
#include "render/execute/character_skin_pass.h"
#include "render/execute/execute_layout.h"
#include "render/execute/gpu_scene.h"
#include "render/execute/upload_ring.h"
#include "render/frontend/character_geometry.h"
#include "render/execute/pipelines.h"
#include "render/frontend/lamp_tables.h"
#include "render/frontend/menu_floor_frame.h"
#include "render/frontend/projection.h"
#include "render/frontend/rt_lighting.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/raytrace/rt_dynamic_pass.h"
#include "render/raytrace/rt_object_light.h"
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/rt_scale.h"
#include "render/raytrace/rt_shadow_pass.h"
#include "view/view_facts.h"

namespace kamata::render {

namespace {

// The frame constants are read by byte offset in the shader (execute_layout.h): a member moved in the stream stops the build here.
static_assert(offsetof(FrameConstants, viewProjection) == FC_VIEW_PROJECTION);
static_assert(offsetof(FrameConstants, unjitteredViewProjection) == FC_UNJITTERED);
static_assert(offsetof(FrameConstants, previousUnjitteredViewProjection) == FC_PREVIOUS_UNJITTERED);
static_assert(offsetof(FrameConstants, skyViewProjection) == FC_SKY);
static_assert(offsetof(FrameConstants, unjitteredSkyViewProjection) == FC_UNJITTERED_SKY);
static_assert(offsetof(FrameConstants, previousUnjitteredSkyViewProjection) == FC_PREVIOUS_UNJITTERED_SKY);
static_assert(offsetof(FrameConstants, cameraPosition) == FC_CAMERA);
static_assert(offsetof(FrameConstants, jitter) == FC_JITTER);
static_assert(offsetof(FrameConstants, fog) == FC_FOG);
static_assert(offsetof(FrameConstants, fogColour) == FC_FOG_COLOUR);
static_assert(sizeof(LitConstants) == LG_BYTES);
static_assert(offsetof(LitConstants, lightCount) == LG_LIGHT_COUNT);
static_assert(RT_OBJECT_SUN_BIAS == kRtObjectSunBias && RT_OBJECT_SUN_BIAS_PER_DISTANCE - kRtObjectSunBiasPerDistance < 1e-9 && kRtObjectSunBiasPerDistance - RT_OBJECT_SUN_BIAS_PER_DISTANCE < 1e-9, "the object shader's sun bias is the values' (rt_layout.h)");
static_assert(RT_PROBE_BYTES == 112, "the probe struct");
static_assert(kLitPropMark == LG_PROP_MARK, "the shader's prop mark is the frontend's");
static_assert((rtOwnerOf(RtKind::Car, 3, 2) >> LG_OWNER_KIND_SHIFT) == LG_OWNER_CAR && (rtOwnerOf(RtKind::Scenery, 3, 2) >> LG_OWNER_KIND_SHIFT) != LG_OWNER_CAR, "the shader's car kind is the frontend's");
static_assert(offsetof(LitConstants, rtSet) == LG_RT_PADDING && offsetof(LitConstants, rtOwner) == LG_RT_PADDING + 4);
static_assert(offsetof(LitConstants, lightDirection) == LG_LIGHT_DIRECTION);
static_assert(offsetof(LitConstants, lightColour) == LG_LIGHT_COLOUR);
static_assert(offsetof(LitConstants, ambient) == LG_AMBIENT);
static_assert(offsetof(FrameConstants, background) == FC_BACKGROUND);
static_assert(offsetof(FrameConstants, renderWidth) == FC_RENDER_WIDTH);
static_assert(offsetof(FrameConstants, billboardAxes) == FC_BILLBOARD_AXES);
static_assert(offsetof(FrameConstants, billboardWeight) == FC_BILLBOARD_WEIGHT);
static_assert(offsetof(FrameConstants, previousBillboardAxes) == FC_PREVIOUS_BILLBOARD_AXES);
// RT lighting L4: the shaders' constants of the cars' lights and the lamps' shadows are the values' (rt_layout.h; a number moved in one and not the other stops the build here).
constexpr bool sameValue(double a, double b) { return a - b < 1e-6 && b - a < 1e-6; }
static_assert(RT_CAR_LIGHTS_PER_PIXEL == kRtCarLightsPerPixel && RT_LAMP_SHADOW_LAMPS == kRtLampShadowLamps, "the shaders' arrays are the values' counts");
static_assert(sameValue(RT_CAR_LIGHT_MIN_WEIGHT, kRtCarLightMinWeight) && sameValue(RT_CAR_LIGHT_CLEARANCE, kRtCarLightClearance) && sameValue(RT_CAR_LIGHT_BIAS, kRtCarLightBias) &&
              sameValue(RT_CAR_LIGHT_BIAS_PER_DISTANCE, kRtCarLightBiasPerDistance) && sameValue(RT_LIGHT_MIN_FACING, kRtLightMinFacing) && sameValue(RT_LAMP_SHADOW_MIN_WEIGHT, kRtLampShadowMinWeight) &&
              sameValue(RT_LAMP_CLEARANCE, kRtLampClearance), "the shaders' limits are the values'");
static_assert(sameValue(RT_CAR_PAINT_KNEE, kRtCarPaintKnee) && sameValue(RT_CAR_PAINT_CEILING, kRtCarPaintCeiling) && sameValue(RT_CAR_REFLECTION_KNEE, kRtCarReflectionKnee) &&
              sameValue(RT_CAR_REFLECTION_CEILING, kRtCarReflectionCeiling) && sameValue(RT_CAR_FRESNEL_CEILING, kRtCarFresnelCeiling) && sameValue(RT_CAR_PROBE_OPEN_SCALE, kRtCarProbeOpenScale), "the shaders' car shoulders and Fresnel ceiling are the values'");

// The room for a frame's transforms: the course's identity, the nine frames of each car of a race (the car, four wheels, four fixed pieces) and its shadow volume's, a transform for each part of each scenery object, and one for each
// tile and platform of the menus' floor.
constexpr std::uint32_t kMaxTransforms = 1 + view::kMaxCars * 10 + kSceneryPartSlots + kMaxMenuFloorTiles + kMaxMenuFloorPlatforms;
// The room for a frame's lit constants (the light and the environment of each car, prop and scenery part): one per car, one for the props and one for each part of each scenery object, and the same again for the
// ray-traced reflections (K9 RT3 review B2: `addRayTracingInstances` makes each object's light again from the facts, so that a car or a part that is not drawn still shades a hit).
constexpr std::uint32_t kMaxLitConstants = 2 * (view::kMaxCars + 1 + kSceneryPartSlots);

// The root constants of a draw (ROOT_WORDS).
struct RootWords {
  std::uint32_t heapBase;
  std::uint32_t material;
  std::uint32_t transform;
  std::uint32_t mode;
  float tint[4];
  std::uint32_t car;
  std::uint32_t variant;
  float uvShift[2];
};
static_assert(sizeof(RootWords) == ROOT_WORDS * 4);

// The shader's modes are the frontend's shadings (execute_layout.h).
static_assert(static_cast<int>(PassShading::World) == MODE_WORLD && static_cast<int>(PassShading::Sky) == MODE_SKY && static_cast<int>(PassShading::Car) == MODE_CAR &&
              static_cast<int>(PassShading::Reflection) == MODE_ENV && static_cast<int>(PassShading::Shadow) == MODE_SHADOW && static_cast<int>(PassShading::Halo) == MODE_HALO &&
              static_cast<int>(PassShading::Glare) == MODE_GLARE && static_cast<int>(PassShading::Sweep) == MODE_SWEEP);
static_assert(static_cast<int>(PassShading::Character) == MODE_CHARACTER && static_cast<int>(PassShading::MenuFloor) == MODE_MENU_FLOOR);
static_assert(kCharacterRowColour == CHARACTER_ROW_COLOUR && kCharacterRowUv == CHARACTER_ROW_UV && sizeof(CharacterVertexGpu) == CHARACTER_VERTEX_BYTES, "the shader reads the character's rows and table as the frontend writes them");
static_assert(kSceneryEnvironmentMode == ENV_MODE_SKY_ONLY && kTunnelEnvironmentMode == ENV_MODE_TUNNEL && kOpenEnvironmentMode == ENV_MODE_OPEN);
static_assert(LAMP_RING_POINTS == kLampRingPoints && static_cast<float>(LAMP_RING_START) == kLampRingStart && static_cast<float>(LAMP_RING_STEP) == kLampRingStep && static_cast<float>(LAMP_RING_Y_SCALE) == kLampRingYScale, "the halo shader's ring is the lamp tables'");
static_assert(static_cast<float>(REFERENCE_ASPECT) == kReferenceAspect && static_cast<float>(REFERENCE_COLUMNS) == kReferenceColumns && static_cast<float>(REFERENCE_ROWS) == kReferenceRows, "the halo shader's reference picture is the projection's");


// What one frame in flight owns: the buffers its constants and transforms are written to and the descriptor set that reaches them (and the scene's
// own tables, which every set repeats).
struct FrameSlot {
  std::shared_ptr<rhi::Buffer> frame, transforms, constants;
  std::shared_ptr<rhi::Buffer> effectVertices, effectIndices;   // the frame's own geometry (`CommandStream::effects`)
  std::shared_ptr<rhi::Buffer> characterTable;   // the opening cinematic's character's table, a slot an entry (`CharacterTick::table`); null for a scene with no character
  std::shared_ptr<rhi::DescriptorSet> set;
};

// The ray-traced world of a scene's GPU buffers from its geometry table (made from the scene, which is not held here): the structures built and compacted, a top-level structure per frame slot. Throws rhi::Error; nothing
// of `gpu` is changed.
RtSceneBuffers rtBuffersOf(const GpuScene& gpu) {
  RtSceneBuffers buffers;
  buffers.vertices = gpu.vertices;
  buffers.indices = gpu.indices;
  for (const MeshPlacement& place : gpu.meshes) buffers.meshes.push_back({place.baseVertex, place.firstIndex});
  return buffers;
}

std::unique_ptr<RayTraceScene> makeRayTraceScene(rhi::Device& device, RtGeometryTable table, const GpuScene& gpu, std::size_t units) {
  return std::make_unique<RayTraceScene>(device, std::move(table), rtBuffersOf(gpu), static_cast<unsigned>(units));
}

// Whether `scene` is the one `gpu` was made from (the ray-traced world reads ranges of `gpu`'s buffers by the scene's mesh ids).
bool isSceneOf(const GpuScene& gpu, const Scene& scene) {
  if (scene.meshes.size() != gpu.meshes.size()) return false;
  for (std::size_t i = 0; i < gpu.meshes.size(); ++i) {
    if (gpu.meshes[i].indexCount != scene.meshes[i].indices.size()) return false;
  }
  return true;
}

}  // namespace

struct Executor::Impl {
  rhi::Device& device;
  GpuScene gpu;
  ScenePipelines pipelines;
  BackgroundFill fill;
  std::size_t pipelineCount = 0;
  std::vector<FrameSlot> slots;
  CharacterSkinPass* skin = nullptr;   // the character's skinning on the GPU, when the host chose it (`setCharacterSkin`): borrowed, the host's; a scene put in place has none
  std::unique_ptr<RayTraceScene> rt;   // the scene's ray-traced world, only when ray tracing is on (K9 RT1); null otherwise, and nothing of it is recorded
  std::shared_ptr<RtDebugPass> debug;  // the dev check picture's pass, made when a view is first asked for (it survives a scene swap)
  RtDebugView debugView = RtDebugView::None;
  // RT lighting (L2a): the course's baked light (a per-vertex stream, made at the scene's load by `bakeLighting`) and what the course pipeline needs of it; null / empty unless the load chose RT lighting.
  std::shared_ptr<const RtLightingBake> lighting;
  std::shared_ptr<rhi::Buffer> lightStream, lightFactors, lightTunnel;
  RtBakeStats bakeStats;
  void bakeLighting(const std::shared_ptr<const RtLightingBake>& bake);
  // RT lighting L3 (docs/status/rt/l3.md): the owner of the objects' light (the lamp grid and the bounce albedo kept from the bake, the probe pass), made by `bakeLighting` when the load made the objects' variants; null
  // otherwise. Whether a frame's car-shaded passes take the objects' light is the frontend's one decision (`RayTracingFrame::objectsLit`); a frame that says so with no owner here is refused (`objectLighting`).
  std::unique_ptr<RtObjectLight> objectLight;
  std::vector<std::uint32_t> probeTransforms;   // (scratch: the transforms a frame's lit object draws use)
  // RT lighting L4: the cars' lights and the lamps' shadows from objects are added after the scene's pass from the light the scene's pixel shaders store in a fourth target (made here for the targets' size, for the frames
  // that are lit; the hosts' scene targets are three), and the pass that does it (made at the load: a pass made in a frame costs that frame 10 ms).
  std::unique_ptr<RtDynamicPass> dynamicPass;
  // One light target for each size of view the executor has drawn (a split screen draws two sizes into one list, so a target is never retired while the list that records it is open); kept across a scene swap and freed with
  // the executor (`~Device` retires them). A size seen for the first time makes its target in that frame (the first lit frame of a race: inside the warm-up).
  std::vector<std::shared_ptr<rhi::Texture>> lightTargets;
  rhi::Texture& lightTargetFor(std::uint32_t width, std::uint32_t height) {
    for (const auto& t : lightTargets) {
      if (t->width() == width && t->height() == height) return *t;
    }
    rhi::TextureDesc d;
    d.fmt = kSceneLightFormat;
    d.w = width;
    d.h = height;
    d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    d.name = "rt scene light";
    lightTargets.push_back(device.createTexture(d));
    return *lightTargets.back();
  }
  bool objectLighting(const RayTracingFrame& rays) const {
    if (!rays.on || !rays.objectsLit) return false;
    if (!objectLight || !lightStream || pipelines.rtObjectSteps.empty()) core::contractViolation("a frame says its objects are lit by RT lighting and the executor holds no owner of the objects' light (the load's bake and the executor's disagree)");
    return true;
  }
  std::unique_ptr<RtShadowPass> shadowPass;   // the ray-traced sun shadow's pass (K9 RT2), made at the first frame that asks for it


  Impl(rhi::Device& d, GpuScene&& scene, ScenePipelines&& made) : device(d), gpu(std::move(scene)), pipelines(std::move(made)), fill(d) { pipelineCount = pipelines.owned.size(); }
  // A scene put in place of another's: the background's pipeline is the old one's, shared (not made again, and not freed under the frames in flight).
  Impl(rhi::Device& d, GpuScene&& scene, ScenePipelines&& made, const BackgroundFill& kept) : device(d), gpu(std::move(scene)), pipelines(std::move(made)), fill(kept) { pipelineCount = pipelines.owned.size(); }

  // A frame slot over this scene: its buffers (`reuse`'s when a slot of the scene it replaces is given: the buffers hold nothing of the scene, and the caller has waited for the slot's last frame before it writes them,
  // so a swap makes only the descriptor set, a few hundredths of a millisecond, instead of five upload buffers a slot, 3 ms) and the descriptor set that reaches them and this scene's tables.
  FrameSlot makeSlot(const FrameSlot* reuse = nullptr) {
    FrameSlot s;
    constexpr std::size_t kFrameBytes = (sizeof(FrameConstants) + 15) & ~std::size_t{15};
    if (reuse != nullptr) {
      s = *reuse;
    } else {
      rhi::BufferDesc frame;
      frame.bytes = kFrameBytes;
      frame.mem = rhi::Memory::Upload;
      frame.usage = rhi::UseShaderRead;
      s.frame = device.createBuffer(frame);
      rhi::BufferDesc transforms;
      transforms.bytes = std::uint64_t{kMaxTransforms} * sizeof(ObjectTransform);
      transforms.mem = rhi::Memory::Upload;
      transforms.usage = rhi::UseShaderRead;
      transforms.stride = sizeof(ObjectTransform);
      s.transforms = device.createBuffer(transforms);
      rhi::BufferDesc lit;
      lit.bytes = std::uint64_t{kMaxLitConstants} * sizeof(LitConstants);
      lit.mem = rhi::Memory::Upload;
      lit.usage = rhi::UseShaderRead;
      lit.stride = sizeof(LitConstants);
      s.constants = device.createBuffer(lit);
      rhi::BufferDesc effectVertices;
      effectVertices.bytes = std::uint64_t{kMaxEffectVertices} * sizeof(SceneVertex);
      effectVertices.mem = rhi::Memory::Upload;
      effectVertices.usage = rhi::UseVertex;
      s.effectVertices = device.createBuffer(effectVertices);
      rhi::BufferDesc effectIndices;
      effectIndices.bytes = std::uint64_t{kMaxEffectIndices} * sizeof(std::uint32_t);
      effectIndices.mem = rhi::Memory::Upload;
      effectIndices.usage = rhi::UseIndex;
      s.effectIndices = device.createBuffer(effectIndices);
    }
    // (a slot reused for another scene keeps its table only when that scene has the same slots; one it does not keep goes to the retire queue: a frame in flight may still read it)
    const bool kept = s.characterTable != nullptr && gpu.characterSlots != 0 && s.characterTable->bytes() == std::uint64_t{gpu.characterSlots} * sizeof(CharacterVertexGpu);
    if (!kept && s.characterTable != nullptr) device.retire(s.characterTable);
    if (gpu.characterSlots != 0 && !kept) {
      rhi::BufferDesc table;
      table.bytes = std::uint64_t{gpu.characterSlots} * sizeof(CharacterVertexGpu);
      table.mem = rhi::Memory::Upload;
      table.usage = rhi::UseShaderRead;
      table.stride = sizeof(CharacterVertexGpu);
      table.name = "character table";
      s.characterTable = device.createBuffer(table);
    } else if (gpu.characterSlots == 0) {
      s.characterTable = nullptr;
    }
    // (the set's character entry is bound by `record`, each frame, to the table the stream's tick makes)
    s.set = device.createDescriptorSet(SCENE_TEXTURE_COLOUR(static_cast<std::uint32_t>(gpu.textures.size())), "scene");   // (two entries a texture: its colour and its alpha)
    s.set->setBuffer(SCENE_SLOT_MATERIALS, gpu.materials.get(), gpu.materialCount, kMaterialGpuBytes);
    s.set->setBuffer(SCENE_SLOT_TRANSFORMS, s.transforms.get(), kMaxTransforms, sizeof(ObjectTransform));
    s.set->setBuffer(SCENE_SLOT_LIT, s.constants.get(), kMaxLitConstants, sizeof(LitConstants));
    s.set->setBuffer(SCENE_SLOT_FRAME, s.frame.get(), static_cast<std::uint32_t>(kFrameBytes / 4), 0);
    s.set->setBuffer(SCENE_SLOT_CHARACTER, s.characterTable.get(), std::max(gpu.characterSlots, 1u), sizeof(CharacterVertexGpu));
    for (std::size_t t = 0; t < gpu.textures.size(); ++t) {
      const auto id = static_cast<std::uint32_t>(t);
      s.set->set(SCENE_TEXTURE_COLOUR(id), gpu.textures[t].get());
      s.set->set(SCENE_TEXTURE_ALPHA(id), gpu.alphaPlanes[t] ? gpu.alphaPlanes[t].get() : gpu.opaqueAlpha.get());
    }
    return s;
  }
};

// Bakes the course's light for the scene in place (its ray-traced world is built): the stream of the vertices up to the end of the course's meshes in the shared buffer (the course's meshes come first; the draws of the
// course pipeline are of these meshes only).
void Executor::Impl::bakeLighting(const std::shared_ptr<const RtLightingBake>& bake) {
  if (!bake || !rt) return;
  std::uint32_t vertices = 0;
  for (std::size_t i = 0; i < bake->meshes.size(); ++i) {
    const auto mesh = static_cast<std::size_t>(bake->meshes[i]);
    if (mesh >= gpu.meshes.size()) core::contractViolation("the bake's input names a mesh the scene on the GPU does not hold");
    vertices = std::max(vertices, static_cast<std::uint32_t>(gpu.meshes[mesh].baseVertex) + bake->meshVertices[i]);
  }
  if (lightStream) device.retire(std::move(lightStream), device.mark());   // (a stream baked earlier may still be read by frames in flight)
  std::vector<float> tunnelWeights(std::max(vertices, 1u), 0.0f);   // the game's tunnel weight of every vertex of the course's meshes, by their place in the shared buffer
  for (std::size_t i = 0; i < bake->tunnelOfMesh.size() && i < bake->meshes.size(); ++i) {
    const MeshPlacement& place = gpu.meshes[static_cast<std::size_t>(bake->meshes[i])];
    for (std::size_t v = 0; v < bake->tunnelOfMesh[i].size(); ++v) tunnelWeights[static_cast<std::size_t>(place.baseVertex) + v] = bake->tunnelOfMesh[i][v];
  }
  rhi::BufferDesc tunnelDesc;
  tunnelDesc.bytes = tunnelWeights.size() * 4;
  tunnelDesc.mem = rhi::Memory::Upload;
  tunnelDesc.stride = 4;
  tunnelDesc.name = "rt tunnel weights";
  if (lightTunnel) device.retire(std::move(lightTunnel), device.mark());
  lightTunnel = device.createBuffer(tunnelDesc, tunnelWeights.data(), tunnelWeights.size() * 4);
  lightStream = bakeCourseLight(device, *rt, *bake, vertices, *lightTunnel, bakeStats);
  rhi::BufferDesc factors;   // the materials' albedo factors, for the reflection rays that hit the course (RT_SLOT_FACTORS)
  factors.bytes = std::max<std::uint64_t>(bake->albedoFactor.size() * 4, 16);
  factors.mem = rhi::Memory::Upload;
  factors.stride = 4;
  factors.name = "rt albedo factors";
  if (lightFactors) device.retire(std::move(lightFactors), device.mark());
  lightFactors = device.createBuffer(factors, bake->albedoFactor.data(), bake->albedoFactor.size() * 4);
  rt->setCourseLight(*lightStream, static_cast<std::uint32_t>(lightStream->bytes()), *lightFactors, static_cast<std::uint32_t>(bake->albedoFactor.size()), *lightTunnel, vertices);
  lighting = bake;
  // D2017: a pass made in the first frame that uses it costs that frame about 10 ms of the submit thread (measured at L3: the lights pass, since removed, at the first frame with a local light; `docs/status/rt/l3.md`).
  // Under RT lighting every pass and every pipeline variant is made here, at the scene's load, so no variant is first used in the race.
  if (!shadowPass) shadowPass = std::make_unique<RtShadowPass>(device, kSceneColourFormat, kSceneReactiveFormat);
  if (!dynamicPass) dynamicPass = std::make_unique<RtDynamicPass>(device, kSceneColourFormat, kSceneReactiveFormat);
  if (pipelines.rtObjectSteps.empty()) return;   // (the load made no objects' variant: the device or the options say no objects' light)
  if (objectLight) objectLight->retire(device, device.mark());   // (an owner made earlier: frames in flight may still read its buffers)
  objectLight = std::make_unique<RtObjectLight>(device, *rt, *bake, kMaxTransforms);   // the objects' light (L3): the lamp grid, the bounce albedo, the probe pass
}

namespace {

// A scene's pipelines: its materials' steps, the steps of its course's and sky's items (`makeItemSteps`) and, on one that splits car items, its cars' splits (`makeCarSplits`).
ScenePipelines scenePipelinesOf(rhi::Device& device, const Scene& scene) {
  ScenePipelines made = makeScenePipelines(device, scene.materials);
  makeItemSteps(device, scene, made);
  makeCarSplits(device, scene, made);
  return made;
}

}  // namespace

struct StagedScene::Impl {
  Impl(rhi::Device& d, const Scene& scene, std::uint64_t ringBytes, bool keep, std::shared_ptr<rhi::Buffer> reused, const RtOptions& rayTracing, std::shared_ptr<const RtGeometryTable> table)
      : device(d), upload(d, scene, ringBytes, std::move(reused)), pipelines(scenePipelinesOf(d, scene)), keepRing(keep) {
    if (rayTracing.enabled) rtTable = table && rayTracing.carLevels == 1 ? *table : buildRtGeometry(scene, rayTracing.carLevels);
    // The structures are sized and allocated here, on the loader's thread (RT2: the swap on the submit thread then only builds, compacts and makes the units); a scene with nothing to trace, a menu's, has none.
    if (rtTable && !rtTable->structures.empty()) rtPrepared = std::make_unique<RayTraceScene>(RayTraceScene::PrepareOnly{}, d, *rtTable, rtBuffersOf(upload.scene()));
    if (rayTracing.enabled && rayTracing.reflections) makeRtReflectionSteps(d, scene.materials, pipelines, rayTracing.rtLighting && rayTracing.bake);   // the ray-traced reflection variant of the scene shader (K9 RT3)
    if (rayTracing.enabled && rayTracing.rtLighting && rayTracing.bake) {   // RT lighting (L2a): the course variant of the scene shader and the bake's input
      lighting = rayTracing.bake;
      makeRtLightingSteps(d, scene.materials, lighting->albedoFactor, pipelines);
      makeRtObjectSteps(d, scene.materials, rayTracing.reflections, pipelines);   // (RT lighting, L3: the objects' light variant of every material)
    }
  }
  std::shared_ptr<const RtLightingBake> lighting;   // set with RT lighting on: baked once the swap has built the ray-traced world (`Executor::replaceScene`)
  rhi::Device& device;
  std::optional<RtGeometryTable> rtTable;   // the ray-tracing geometry, only when ray tracing was asked for with the scene
  bool rtBegun = false;                        // the staged build was started (`stepRayTracing`)
  std::unique_ptr<RayTraceScene> rtPrepared;   // its structures, sized and allocated (`Executor::replaceScene` builds them, compacts them and makes the frame units)
  StagedUpload upload;
  ScenePipelines pipelines;
  bool keepRing = false;          // the copy ring is the caller's to retire once the copies are submitted (`takeRing`)
  std::shared_ptr<rhi::Object> ring;   // the ring, taken out of the upload when the last copy was submitted, until the caller takes it
  bool copiesSubmitted = false;   // every slice is submitted
  std::uint64_t copied = 0;   // the fence value the GPU reaches after the copies
};

StagedScene::StagedScene(rhi::Device& device, const Scene& scene, std::uint64_t ringBytes, bool keepRing, std::shared_ptr<rhi::Buffer> reusedRing, const RtOptions& rayTracing, std::shared_ptr<const RtGeometryTable> table)
    : impl_(std::make_unique<Impl>(device, scene, ringBytes, keepRing, std::move(reusedRing), rayTracing, std::move(table))) {}
// A scene that is dropped (a failed, an unfinished or an abandoned swap), on whatever thread: what it still holds goes to the retire queue at the last copy's fence (0: none was submitted), so that nothing is
// freed under copies in flight and nothing of the RHI is released off the submit thread.
StagedScene::~StagedScene() {
  if (!impl_) return;
  StagedScene::Impl& s = *impl_;
  if (!s.copiesSubmitted) {
    for (std::shared_ptr<rhi::Object>& stage : s.upload.takeStaging()) {
      if (stage) s.device.retire(std::move(stage), s.copied);
    }
  }
  if (s.ring) s.device.retire(std::move(s.ring), s.copied);   // (a ring nobody took)
  if (s.rtPrepared) s.rtPrepared->retire(s.device, std::max(s.copied, s.rtPrepared->lastSubmitted()));   // (structures made for a swap that did not happen: after the builds submitted for them too)
  s.upload.retireDestinations(s.device, s.copied);   // nothing is left when the scene was taken
  for (const auto& pipeline : s.pipelines.owned) {   // (none when the scene was taken)
    if (pipeline) s.device.retire(pipeline, s.copied);
  }
}
std::uint64_t StagedScene::bytes() const { return impl_->upload.bytes(); }
bool StagedScene::copiesSubmitted() const { return impl_->copiesSubmitted; }
RetireOnDrop StagedScene::takeRing() {
  Impl& s = *impl_;
  return s.ring ? RetireOnDrop(s.device, std::move(s.ring), s.copied) : RetireOnDrop();
}

Executor::Executor(rhi::Device& device, const Scene& scene, unsigned frameSlots) : impl_(std::make_unique<Impl>(device, render::uploadScene(device, scene), scenePipelinesOf(device, scene))) {
  for (unsigned i = 0; i < std::max(frameSlots, 1u); ++i) impl_->slots.push_back(impl_->makeSlot());
}

void Executor::setCharacterSkin(CharacterSkinPass* pass) {
  Impl& m = *impl_;
  if (pass != nullptr && (pass->frameSlots() < m.slots.size() || pass->slotCount() != m.gpu.characterSlots)) core::contractViolation("the character skin pass does not fit the executor's frame slots or the scene's character slots");
  if (pass != nullptr) pass->submitUploads();   // (a pass made on a loader thread: its copies go before any frame records, not inside a frame's list)
  m.skin = pass;
}

void Executor::uploadSlice(StagedScene& staged, std::uint64_t budget) {
  StagedScene::Impl& s = *staged.impl_;
  if (s.copiesSubmitted || !s.upload.canRecord()) return;   // (the ring has no room yet: no empty list is submitted)
  rhi::Device& device = impl_->device;
  rhi::CommandList* cl = device.begin();
  s.copiesSubmitted = s.upload.recordSlice(*cl, budget);
  s.copied = device.submit(cl);
  s.upload.submitted(s.copied);   // the ring's room this slice used comes back after it
  lastSubmit_ = std::max(lastSubmit_, s.copied);
  if (s.copiesSubmitted) {
    if (s.keepRing) s.ring = s.upload.takeRing();
    for (std::shared_ptr<rhi::Object>& stage : s.upload.takeStaging()) {
      if (stage) device.retire(std::move(stage), s.copied);   // the staging lives until the last copy is done (the retire queue's alone: it parks and frees them a few a frame)
    }
  }
}

bool Executor::stepRayTracing(StagedScene& staged, double budgetMs) {
  StagedScene::Impl& s = *staged.impl_;
  if (!s.rtPrepared) return true;
  if (!s.copiesSubmitted) return false;   // (the builds read the scene's buffers: after their copies, which the queue then orders before them)
  if (s.rtPrepared->finished()) return true;
  if (s.rtBegun == false) {
    s.rtPrepared->beginFinish(static_cast<unsigned>(impl_->slots.size()));
    s.rtBegun = true;
  }
  const bool done = s.rtPrepared->stepFinish(budgetMs);
  lastSubmit_ = std::max(lastSubmit_, s.rtPrepared->lastSubmitted());
  return done;
}

bool Executor::sceneReady() const { return impl_->device.completed() >= sceneFence_; }

void Executor::uploadRest(StagedScene& staged, std::uint32_t maxWaits) {
  StagedScene::Impl& s = *staged.impl_;
  for (std::uint32_t waits = 0;; ++waits) {   // only when the ring has no room does this wait for the GPU to pass the slices before
    uploadSlice(staged, ~std::uint64_t{0});
    if (s.copiesSubmitted || waits == maxWaits) return;
    s.upload.waitForRoom();
  }
}

void Executor::replaceScene(StagedScene& staged) {
  StagedScene::Impl& s = *staged.impl_;
  uploadRest(staged);   // what the slices left (a caller that sliced the whole wait has nothing left)
  // The ray-traced world is built from the staged buffers before anything is swapped: a failure (the device, a scene with too many rows) throws with the executor and the staged scene as they were. It waits for the
  // GPU (the copies, then its builds), on this thread, before the swap; a scene with nothing to trace, a menu's, has no ray-traced world (a stream that asks for one fails its check).
  std::unique_ptr<RayTraceScene> rt;
  std::uint64_t fence = s.copied;
  if (s.rtPrepared) {
    s.rtPrepared->finish(static_cast<unsigned>(impl_->slots.size()));   // (what the slices left; a throw leaves the prepared scene with the staged one, which retires it)
    fence = std::max(fence, s.rtPrepared->lastSubmitted());
    lastSubmit_ = std::max(lastSubmit_, fence);
    rt = std::move(s.rtPrepared);
  }
  swapIn(s.upload.take(), std::move(s.pipelines), fence, std::move(rt));
  if (s.lighting && impl_->rt) impl_->bakeLighting(s.lighting);   // RT lighting (L2a): the course's light, baked at the load, waiting for the GPU
}

void Executor::dropScene() {
  rhi::Device& device = impl_->device;
  if (!empty_) {   // the scene of nothing, made once (its three small buffers, one material row) and shared by every drop: a drop then makes only the slots' descriptor sets
    Scene none;
    none.materials.emplace_back();   // (a material table's view must name one row at least)
    StagedUpload upload(device, none);   // (no pipelines: a scene of nothing draws nothing)
    rhi::CommandList* cl = device.begin();
    upload.recordSlice(*cl, ~std::uint64_t{0});
    emptyFence_ = device.submit(cl);
    upload.submitted(emptyFence_);
    for (const std::shared_ptr<rhi::Object>& stage : upload.staging()) {
      if (stage) device.retire(stage, emptyFence_);
    }
    lastSubmit_ = std::max(lastSubmit_, emptyFence_);
    empty_ = std::make_shared<const GpuScene>(upload.take());
  }
  swapIn(GpuScene(*empty_), ScenePipelines{}, emptyFence_);
}

void Executor::swapIn(GpuScene&& scene, ScenePipelines&& pipelines, std::uint64_t sceneFence, std::unique_ptr<RayTraceScene> rayTraced) {
  rhi::Device& device = impl_->device;
  auto fresh = std::make_unique<Impl>(device, std::move(scene), std::move(pipelines), impl_->fill);
  const std::size_t slots = impl_->slots.size();
  for (std::size_t i = 0; i < slots; ++i) fresh->slots.push_back(fresh->makeSlot(&impl_->slots[i]));
  // The old scene's resources go to the device's retire queue, which frees them after the last list that may use them and at a few a time (a scene is hundreds of resources: freeing them on this thread took a
  // second); the old executor's own object holds only references by then.
  const std::uint64_t lastUse = device.mark();
  Impl& old = *impl_;
  const auto retire = [&](const std::shared_ptr<rhi::Object>& object) {
    if (object) device.retire(object, lastUse);
  };
  // (the character's skin pass is the host's, borrowed: the new Impl has none, and the host's owner outlives the frames in flight)
  retire(old.gpu.vertices);
  retire(old.gpu.indices);
  retire(old.gpu.materials);
  retire(old.lightStream);
  retire(old.lightTunnel);
  retire(old.lightFactors);   // (RT lighting, L2a: frames in flight read the course's baked light as a vertex buffer)
  if (old.objectLight) old.objectLight->retire(device, lastUse);   // (RT lighting, L3: the objects' lamp grid and albedo)
  for (const auto& texture : old.gpu.textures) retire(texture);
  for (const auto& plane : old.gpu.alphaPlanes) {
    if (plane) retire(plane);
  }
  if (old.gpu.opaqueAlpha) retire(old.gpu.opaqueAlpha);
  for (const auto& pipeline : old.pipelines.owned) retire(pipeline);
  for (const FrameSlot& slot : old.slots) retire(slot.set);   // (the slots' buffers go on in the new scene's slots)
  if (old.rt) old.rt->retire(device, lastUse);   // (the new scene has none until it builds its own)
  fresh->rt = std::move(rayTraced);
  fresh->lightTargets = std::move(old.lightTargets);   // (a size's target outlives the scene: the frames in flight of the old scene drew into it and a retire at a swap would free it under the new scene's next frame)
  fresh->debug = old.debug;                      // the check picture's pass and its view are the executor's, not the scene's
  fresh->debugView = old.debugView;
  if (fresh->debug) fresh->debug->setMaterialPalette({});   // (the palette is of the old scene's materials)
  impl_ = std::move(fresh);
  sceneFence_ = sceneFence;   // after the swap has gone through
}

void Executor::enableRayTracing(const Scene& scene, const RtOptions& options, std::shared_ptr<const RtGeometryTable> table) {
  Impl& m = *impl_;
  if (options.enabled && !isSceneOf(m.gpu, scene)) core::contractViolation("Executor::enableRayTracing is given a scene other than the one in place");
  std::unique_ptr<RayTraceScene> made;   // (made before the old one goes: a failure leaves the executor as it was)
  if (options.enabled) made = makeRayTraceScene(m.device, table && options.carLevels == 1 ? *table : buildRtGeometry(scene, options.carLevels), m.gpu, m.slots.size());
  if (options.enabled && options.reflections && m.pipelines.rtReflectionSteps.empty()) makeRtReflectionSteps(m.device, scene.materials, m.pipelines, options.rtLighting && options.bake);   // (the ray-traced reflection variant, K9 RT3)
  if (options.enabled && options.rtLighting && options.bake && m.pipelines.rtLightingSteps.empty()) makeRtLightingSteps(m.device, scene.materials, options.bake->albedoFactor, m.pipelines);   // (RT lighting, L2a)
  if (options.enabled && options.rtLighting && options.bake) makeRtObjectSteps(m.device, scene.materials, options.reflections, m.pipelines);   // (RT lighting, L3)
  if (m.rt) m.rt->retire(m.device, m.device.mark());
  m.rt = std::move(made);
  if (options.enabled && options.rtLighting && options.bake) m.bakeLighting(options.bake);   // (the course's light, baked now, waiting for the GPU)
}

std::uint64_t Executor::sceneTextureLevels() const {
  std::uint64_t levels = 0;
  for (const auto& texture : impl_->gpu.textures) levels += texture->desc().mips;
  return levels;
}
const RtBuildStats* Executor::rayTracingStats() const { return impl_->rt ? &impl_->rt->stats() : nullptr; }
const RtBakeStats* Executor::bakeStats() const { return impl_->lightStream ? &impl_->bakeStats : nullptr; }

void Executor::setRayTracingDebug(RtDebugView view, std::vector<std::uint32_t> materialPalette) {
  Impl& m = *impl_;
  m.debugView = view;
  if (view != RtDebugView::None && !m.debug) m.debug = std::make_shared<RtDebugPass>(m.device);
  if (view == RtDebugView::Classes) m.debug->setMaterialPalette(std::move(materialPalette));
}

std::shared_ptr<rhi::Texture> Executor::rayTracingDebugPicture() const { return impl_->debug ? impl_->debug->picture() : nullptr; }

Executor::~Executor() {
  if (impl_ && !gpuDone_) impl_->device.flushForTeardown();  // the GPU may still read what this object owns (unless its owner waited for it: `noteGpuDone`)
}

unsigned Executor::frameSlots() const { return static_cast<unsigned>(impl_->slots.size()); }

std::size_t Executor::pipelineCount() const { return impl_->pipelineCount; }

bool Executor::stencilFromShader() const { return impl_->pipelines.stencilFromShader; }

core::Status Executor::check(const CommandStream& stream) const {
  const Impl& m = *impl_;
  if (stream.transforms.size() > kMaxTransforms) return core::failed("the stream has " + std::to_string(stream.transforms.size()) + " transforms, over the " + std::to_string(kMaxTransforms) + " a frame holds");
  if (stream.constants.size() > kMaxLitConstants) return core::failed("the stream has " + std::to_string(stream.constants.size()) + " lit constants, over the " + std::to_string(kMaxLitConstants) + " a frame holds");
  for (const LitConstants& lit : stream.constants) {
    if (lit.mode != 0 && std::max(lit.skyTexture, lit.stripTexture) >= m.gpu.textures.size()) return core::failed("an environment names a picture the scene does not have");
  }
  if (stream.effects.vertices.size() > kMaxEffectVertices || stream.effects.indices.size() > kMaxEffectIndices) return core::failed("the stream's own geometry is over the room a frame holds");
  if (stream.rayTracing.on) {   // (a stream with it off is checked by nothing here: the off path has no new test)
    if (!m.rt) return core::failed("the stream asks for ray tracing and the scene in place has no ray-traced world (Executor::enableRayTracing, or a StagedScene made with RtOptions)");
    if (auto s = m.rt->check(stream.rayTracing); !s.ok()) return s;
  }
  if (!stream.character.skinParts.empty()) {   // skinned on the GPU: the skin pass must be there, the tick must not hold the CPU's table too, and the pass must take what the parts name
    if (m.skin == nullptr) return core::failed("the stream's character is to be skinned on the GPU and the executor has no skin pass");
    if (!stream.character.table.empty()) return core::failed("the stream's character has a table and parts to skin");
    if (auto s = m.skin->check(stream.character); !s.ok()) return s;
  }
  {
    const CharacterTick& character = stream.character;
    std::uint64_t entries = 0;
    for (const CharacterSlotRange& range : character.written) {
      if (std::uint64_t{range.first} + range.count > m.gpu.characterSlots) return core::failed("the stream's character table writes slots " + std::to_string(range.first) + " to " + std::to_string(std::uint64_t{range.first} + range.count) + " of the scene's " + std::to_string(m.gpu.characterSlots));
      entries += range.count;
    }
    if (entries != character.table.size()) return core::failed("the stream's character slot ranges hold " + std::to_string(entries) + " entries and its table " + std::to_string(character.table.size()));
  }
  for (const std::uint32_t index : stream.effects.indices) {
    if (index >= stream.effects.vertices.size()) return core::failed("an effect index names a vertex the stream does not have");
  }
  for (std::size_t p = 0; p < stream.draws.size(); ++p) {
    for (const Draw& draw : stream.draws[p]) {
      if (draw.mesh == kEffectMesh) {
        if (kPassInfo[p].readsLitConstants) return core::failed("a draw of the " + std::string(kPassInfo[p].name) + " pass takes the frame's own geometry");
        if (std::uint64_t{draw.firstIndex} + draw.indexCount > stream.effects.indices.size()) return core::failed("a draw takes indices " + std::to_string(draw.firstIndex) + " to " + std::to_string(std::uint64_t{draw.firstIndex} + draw.indexCount) + " of the stream's own " + std::to_string(stream.effects.indices.size()));
        if (static_cast<std::size_t>(draw.material) >= m.gpu.materialCount) return core::failed("a draw names material " + std::to_string(static_cast<std::uint32_t>(draw.material)) + ", which the scene does not have");
        if (draw.transform >= stream.transforms.size()) return core::failed("a draw names transform " + std::to_string(draw.transform) + ", which the stream does not have");
        continue;
      }
      if (kPassInfo[p].readsLitConstants && draw.constants >= stream.constants.size()) return core::failed("a draw of the " + std::string(kPassInfo[p].name) + " pass names lit constants the stream does not have");
      const auto mesh = static_cast<std::size_t>(draw.mesh);
      if (mesh >= m.gpu.meshes.size()) return core::failed("a draw names mesh " + std::to_string(mesh) + ", which the scene does not have");
      if (std::uint64_t{draw.firstIndex} + draw.indexCount > m.gpu.meshes[mesh].indexCount) {
        return core::failed("a draw of mesh " + std::to_string(mesh) + " takes indices " + std::to_string(draw.firstIndex) + " to " + std::to_string(std::uint64_t{draw.firstIndex} + draw.indexCount) + " of its " + std::to_string(m.gpu.meshes[mesh].indexCount));
      }
      if (static_cast<std::size_t>(draw.material) >= m.gpu.materialCount) return core::failed("a draw names material " + std::to_string(static_cast<std::uint32_t>(draw.material)) + ", which the scene does not have");
      if (draw.transform >= stream.transforms.size()) return core::failed("a draw names transform " + std::to_string(draw.transform) + ", which the stream does not have");
    }
  }
  return core::done();
}

namespace {

// The frame's constants, transforms, lit constants, own geometry and the CPU's character table, copied to the slot's upload buffers (the caller has made sure the GPU is done with the slot's last frame).
void uploadFrame(const FrameSlot& frame, const CommandStream& stream) {
  std::memcpy(frame.frame->mapped(), &stream.frame, sizeof(FrameConstants));
  if (!stream.transforms.empty()) std::memcpy(frame.transforms->mapped(), stream.transforms.data(), stream.transforms.size() * sizeof(ObjectTransform));
  if (!stream.constants.empty()) std::memcpy(frame.constants->mapped(), stream.constants.data(), stream.constants.size() * sizeof(LitConstants));

  if (!stream.effects.vertices.empty()) std::memcpy(frame.effectVertices->mapped(), stream.effects.vertices.data(), stream.effects.vertices.size() * sizeof(SceneVertex));
  if (!stream.effects.indices.empty()) std::memcpy(frame.effectIndices->mapped(), stream.effects.indices.data(), stream.effects.indices.size() * sizeof(std::uint32_t));
  if (!stream.character.table.empty()) {   // the ranges of slots, one after the other in the table
    std::size_t at = 0;
    for (const CharacterSlotRange& range : stream.character.written) {
      std::memcpy(frame.characterTable->mapped() + std::size_t{range.first} * sizeof(CharacterVertexGpu), stream.character.table.data() + at, std::size_t{range.count} * sizeof(CharacterVertexGpu));
      at += range.count;
    }
  }
}

// The character's table: the skin pass's when the tick has parts to skin (recorded first, in its own scope: the scene's vertex shader reads it), else the CPU's. `skin` is null when the executor has none (`check` has
// refused a stream that needs it).
void bindCharacter(rhi::CommandList& cl, const GpuScene& gpu, CharacterSkinPass* skin, FrameSlot& frame, const CommandStream& stream, unsigned slot) {
  if (gpu.characterSlots == 0) return;
  const bool onGpu = !stream.character.skinParts.empty();
  if (onGpu) skin->record(cl, stream.character, slot);
  frame.set->setBuffer(SCENE_SLOT_CHARACTER, onGpu ? &skin->table(slot) : frame.characterTable.get(), gpu.characterSlots, sizeof(CharacterVertexGpu));
}

// The scene's passes, recorded into one command list: the render pass over the colour, motion and reactive targets (and the depth, except while the halos and the glares read it as a texture), the scene's vertex
// and index buffers or the frame's own, and the draws of each pass kind.
struct PassRecorder {
  rhi::CommandList& cl;
  const SceneTargets& targets;
  const GpuScene& gpu;
  const ScenePipelines& pipelines;
  const FrameSlot& frame;
  rhi::VertexBinding sceneBinding;
  rhi::VertexBinding effectBinding;
  bool depthAttached = true;
  bool onEffects = false;   // the scene's vertex and index buffers are bound until a draw takes the frame's own geometry; the buffers are put back for the draw after it
  // K9 RT3: the cars' and the scenery objects' environment passes use the ray-traced reflection variant of the scene shader.
  const std::vector<PassSteps>* reflectionSteps = nullptr;
  // RT lighting (L2a): the course's two passes draw their lit surfaces with the variant that reads the baked light (a second vertex buffer, bound before each such pass's draws), the albedo factor of the material in the
  // draw's tint; a material the variant has no steps for keeps its default steps.
  const std::vector<PassSteps>* lightingSteps = nullptr;
  const std::vector<float>* lightingFactors = nullptr;
  rhi::VertexBinding lightBinding{};
  rhi::Texture* lightTarget = nullptr;   // RT lighting L4: the scene pass's fourth attachment, when the frame's objects are lit (the pipelines of the lit surfaces write it)
  // RT lighting L3: the steps of the car-shaded passes made with the objects' light (and, for the environment passes under ray-traced reflections, the reflection variant of them).
  const std::vector<PassSteps>* objectSteps = nullptr;
  const std::vector<PassSteps>* objectReflectSteps = nullptr;

  // What one pass kind's draws have set so far: the pipeline, the stencil reference and the blend constant (each set when it changes).
  struct StepState {
    rhi::Pipeline* bound = nullptr;
    int reference = -1;
    int blendConstant = -1;   // over 128
  };

  PassRecorder(rhi::CommandList& list, const SceneTargets& t, const GpuScene& scene, const ScenePipelines& made, const FrameSlot& slotFrame)
      : cl(list), targets(t), gpu(scene), pipelines(made), frame(slotFrame),
        sceneBinding{scene.vertices.get(), 0, static_cast<std::uint32_t>(scene.vertices->bytes()), sizeof(SceneVertex)},
        effectBinding{slotFrame.effectVertices.get(), 0, static_cast<std::uint32_t>(slotFrame.effectVertices->bytes()), sizeof(SceneVertex)} {}

  void beginPass(bool clear, bool attachDepth) {
    const float* clearColour = targets.colour->desc().clear.colour;   // the colour starts as its creation value, then the first draw fills it with the fog colour
    rhi::PassDesc pass;
    const rhi::PassDesc::Load load = clear ? rhi::PassDesc::Clear : rhi::PassDesc::Keep;
    pass.colors[0] = {targets.colour.get(), load, {clearColour[0], clearColour[1], clearColour[2], clearColour[3]}};
    pass.colors[1] = {targets.motion.get(), load, {0.0f, 0.0f, 0.0f, 0.0f}};
    pass.colors[2] = {targets.reactive.get(), load, {0.0f, 0.0f, 0.0f, 0.0f}};
    if (lightTarget != nullptr) pass.colors[3] = {lightTarget, load, {0.0f, 0.0f, 0.0f, 0.0f}};
    if (attachDepth) {
      pass.depth = targets.depth.get();
      pass.depthLoad = load;
      pass.clearDepth = targets.depth->desc().clear.depth;
      pass.clearStencil = targets.depth->desc().clear.stencil;
    }
    cl.beginPass(pass);
  }

  void bindGeometry(bool effects) {
    cl.setVertexBuffers(0, effects ? &effectBinding : &sceneBinding, 1);
    if (effects) cl.setIndexBuffer(frame.effectIndices.get(), 0, static_cast<std::uint32_t>(frame.effectIndices->bytes()));
    else cl.setIndexBuffer(gpu.indices.get(), 0, static_cast<std::uint32_t>(gpu.indices->bytes()));
    onEffects = effects;
  }

  // The scene's pass: cleared at its start, with the depth attached (the background's fill first). The halos and the glares (`readsDepthAsTexture`) read the depth as a texture, so the pass is ended before them,
  // the depth made readable and a pass begun on the colour targets alone, and after them the depth is attached again and the pass goes on (nothing is cleared again).
  void begin(BackgroundFill& fill, const CommandStream& stream) {
    beginPass(true, true);
    fill.record(cl, stream.frame.background, targets.colour->desc().clear.colour[3], targets.width, targets.height);
    bindPassState();
  }

  // What a pass that has just begun needs before its first draw: the layout, the viewport, the scissor and the geometry the draws before it had bound (the scene's, until a draw takes the frame's own).
  void bindPassState() {
    cl.bindLayout(sceneLayout());
    cl.setViewport({0.0f, 0.0f, static_cast<float>(targets.width), static_cast<float>(targets.height)});
    cl.setScissor({0, 0, static_cast<std::int32_t>(targets.width), static_cast<std::int32_t>(targets.height)});
    bindGeometry(onEffects);
  }

  // The start of a part after the first (K10 deck pacing): a list of its own, so nothing is bound and nothing is cleared. The colours and the depth hold what the parts before drew; `attachDepth` is what the part's first pass
  // needs of the depth (it is a texture to the halos and the glares), moved from the state the part before left it in.
  void resume(bool attachDepth) {
    depthAttached = attachDepth;
    cl.use(targets.depth.get(), attachDepth ? rhi::UseDepthStencil : rhi::UseShaderRead);
    beginPass(false, attachDepth);
    bindPassState();
  }

  // The ray-traced sun shadow and (RT lighting, L4) the dynamic light's pass run inside the scene's pass: the sun pass before the first object is drawn (under RT lighting) or between the car bodies and what the game draws after its
  // shadow volume (the glass, the reflections, the glows, trails, sparks and smoke); the dynamic light's pass at the second. At each the scene's pass is ended, the callback records its own passes (reading the depth) and ends and
  // begins the scene's scope (the frame log's scene column adds the parts), and the scene's pass goes on, nothing cleared, with its state bound again. Each callback is called once.
  std::function<void()> rayPasses, raySunFirst;
  void interruptFor(std::function<void()>& callback) {
    cl.endPass();
    cl.use(targets.depth.get(), rhi::UseShaderRead);
    callback();
    cl.use(targets.depth.get(), depthAttached ? rhi::UseDepthStencil : rhi::UseShaderRead);
    beginPass(false, depthAttached);
    bindPassState();
    callback = nullptr;
  }

  // The draws of `part`, the pass kinds in order. A part that begins inside a pass starts that pass's draws at its cut; the pipeline and the states of each pass's first draw are set afresh (`StepState`).
  void recordPasses(const CommandStream& stream, const ScenePart& part) {
    // The environment passes of the cars and the scenery objects hold the ray-traced reflections: their draws are timed in a scope of their own (`kRtReflectionsPassName`, the frame log's rt_reflections column) and not the scene's.
    bool inReflections = false;
    const auto reflectionScope = [&](bool want) {
      if (want == inReflections) return;
      cl.endScope();
      cl.beginScope(want ? kRtReflectionsPassName : kScenePassName);
      inReflections = want;
    };
    for (std::size_t p = part.begin.pass; p < kPassCount && p <= part.end.pass; ++p) {
      const PassInfo& info = kPassInfo[p];
      if (raySunFirst && p == static_cast<std::size_t>(PassKind::Props)) interruptFor(raySunFirst);   // (RT lighting L3: before the first object is drawn)
      if (rayPasses && info.shading == PassShading::Shadow) interruptFor(rayPasses);   // (where the game's volume is, whether or not any car still draws one)
      const std::span<const Draw> draws = drawsOfPart(stream, part, p);
      if (draws.empty()) continue;
      const bool reflective = reflectionSteps != nullptr && (p == static_cast<std::size_t>(PassKind::CarEnvironment) || p == static_cast<std::size_t>(PassKind::SceneObjectEnvironment));
      reflectionScope(reflective);
      if (readsDepthAsTexture(info.shading) == depthAttached) {
        depthAttached = !depthAttached;
        cl.endPass();
        cl.use(targets.depth.get(), depthAttached ? rhi::UseDepthStencil : rhi::UseShaderRead);
        beginPass(false, depthAttached);
      }
      const bool lit = lightingSteps != nullptr && (p == static_cast<std::size_t>(PassKind::Course0) || p == static_cast<std::size_t>(PassKind::Course1));
      if (lit) cl.setVertexBuffers(1, &lightBinding, 1);
      // RT lighting L3: the car-shaded passes (props, scenery objects, car bodies, glass, the environment passes) take the objects' light variant of the steps, the environment passes with the ray-traced reflections the one that has them.
      const std::vector<PassSteps>* steps = reflective ? reflectionSteps : nullptr;
      if (objectSteps != nullptr && usesObjectLight(info)) steps = reflective && objectReflectSteps != nullptr ? objectReflectSteps : objectSteps;
      // The sky's and the course's passes draw the scene's items, whose own steps were made (`makeItemSteps`: they count on the picture's alpha being the cleared one, which holds until the course is drawn).
      const bool items = p == static_cast<std::size_t>(PassKind::Sky) || p == static_cast<std::size_t>(PassKind::Course0) || p == static_cast<std::size_t>(PassKind::Course1);
      const bool cars = p == static_cast<std::size_t>(PassKind::CarBodies) && steps == nullptr && !pipelines.carSplits.empty();   // (the plain steps' bodies: not the objects' light variant)
      recordPass(info.shading, draws, steps, lit, items && !pipelines.itemSteps.empty(), cars);
    }
    reflectionScope(false);
    cl.endPass();
  }

  // A shadow is drawn in its own three steps (the volume's front faces, its back faces, the darkening: `ScenePipelines::shadow`), a halo or a glare in its one (`ScenePipelines::halo`, `glare`); every other draw as many
  // times as its material's state needs (the pixels that pass its alpha test, the ones that fail it).
  void recordPass(PassShading shading, std::span<const Draw> draws, const std::vector<PassSteps>* materialSteps = nullptr, bool lit = false, bool items = false, bool cars = false) {
    const auto mode = static_cast<std::uint32_t>(shading);
    StepState state;
    if (materialSteps == nullptr) materialSteps = worldShading(shading) ? &pipelines.worldSteps : &pipelines.steps;
    for (const Draw& draw : draws) {
      const auto material = static_cast<std::size_t>(draw.material);
      if (lit && draw.mesh != kEffectMesh && (*lightingSteps)[material].count != 0) {   // the baked light's variant (the frame's own geometry has no baked light): the factor of the class times the draw's tint (white for the course)
        const float f = (*lightingFactors)[material];
        Draw tinted = draw;
        tinted.tint = {draw.tint.x * f, draw.tint.y * f, draw.tint.z * f, draw.tint.w};
        const PassSteps& steps = (*lightingSteps)[material];
        for (unsigned s = 0; s < steps.count; ++s) recordStep(tinted, mode, steps.step[s], state);
        continue;
      }
      if (cars && materialSteps == &pipelines.steps) {
        if (const CarSplit* split = carSplitOf(draw)) {
          recordSplit(draw, mode, *split, state);
          continue;
        }
      }
      const PassSteps* own = &(*materialSteps)[material];
      if (own->count == 0 && materialSteps == &pipelines.worldSteps) own = &pipelines.steps[material];   // a material only a car's pass was expected to draw has no world steps: the general ones draw it, the same picture
      if (items && materialSteps == &pipelines.worldSteps) own = itemStepsOf(draw, own);
      const PassSteps& steps = shading == PassShading::Shadow ? pipelines.shadow : readsDepthAsTexture(shading) ? overlayOf(shading) : *own;
      for (unsigned s = 0; s < steps.count; ++s) recordStep(draw, mode, steps.step[s], state);
    }
  }

  // The steps of a draw that is a whole item of a scene mesh with the item's own material, where the item's alpha bounds gave it steps of its own (`makeItemSteps`: the course's and the sky's); `own` otherwise.
  const PassSteps* itemStepsOf(const Draw& draw, const PassSteps* own) const {
    if (draw.mesh == kEffectMesh) return own;
    const auto at = pipelines.itemSteps.find(itemKey(draw.mesh, draw.firstIndex));
    if (at == pipelines.itemSteps.end() || at->second.indexCount != draw.indexCount || at->second.material != draw.material) return own;
    const bool shifted = draw.uvShift[0] != 0.0f || draw.uvShift[1] != 0.0f;
    return shifted && !at->second.anyShift ? own : &at->second.steps;   // (an item's bounds are of its own coordinates unless they were taken over the whole texture: a window glass's redraw)
  }

  // The split of a draw that is a whole car item with the item's own material, where the device split it (`makeCarSplits`); none otherwise.
  const CarSplit* carSplitOf(const Draw& draw) const {
    if (draw.mesh == kEffectMesh || draw.uvShift[0] != 0.0f || draw.uvShift[1] != 0.0f) return nullptr;
    const auto at = pipelines.carSplits.find(itemKey(draw.mesh, draw.firstIndex));
    if (at == pipelines.carSplits.end() || at->second.indexCount != draw.indexCount || at->second.material != draw.material) return nullptr;
    return &at->second;
  }

  // A split car item (`CarSplit`): the material's steps in their order; in the one that keeps the pixels of alpha one the runs in index order, the solid ones with the split's own step, elsewhere the other runs alone.
  void recordSplit(const Draw& draw, std::uint32_t mode, const CarSplit& split, StepState& state) {
    const PassSteps& steps = pipelines.steps[static_cast<std::size_t>(draw.material)];
    forEachSplitDraw(steps.count, split.oneStep, split.runs, [&](unsigned s, std::size_t run, bool solid) {
      Draw part = draw;
      part.firstIndex = split.runs[run].firstIndex;
      part.indexCount = split.runs[run].indexCount;
      recordStep(part, mode, solid ? split.solid : steps.step[s], state);
    });
  }

  // The step of a halo or a glare.
  const PassSteps& overlayOf(PassShading shading) const { return shading == PassShading::Halo ? pipelines.halo : pipelines.glare; }

  void recordStep(const Draw& draw, std::uint32_t mode, const PassStep& step, StepState& state) {
    if (step.pipeline != state.bound) cl.setPipeline(state.bound = step.pipeline);
    if (!step.stencilFromShader && state.reference != step.stencilRef) cl.setStencilRef(static_cast<std::uint8_t>(state.reference = step.stencilRef));   // (a step whose shader gives the reference leaves it as it is)
    if (state.blendConstant != step.blendConstant) cl.setBlendFactor(static_cast<float>(state.blendConstant = step.blendConstant) / 128.0f);
    const RootWords words{frame.set->baseIndex(), static_cast<std::uint32_t>(draw.material), draw.transform, mode, {draw.tint.x, draw.tint.y, draw.tint.z, draw.tint.w}, draw.constants, step.variant, {draw.uvShift[0], draw.uvShift[1]}};
    cl.setConstants(0, &words, ROOT_WORDS);
    const bool effects = draw.mesh == kEffectMesh;
    if (effects != onEffects) bindGeometry(effects);
    if (effects) {
      cl.drawIndexed(draw.indexCount, draw.firstIndex, 0);
    } else {
      const MeshPlacement& at = gpu.meshes[static_cast<std::size_t>(draw.mesh)];
      cl.drawIndexed(draw.indexCount, at.firstIndex + draw.firstIndex, at.baseVertex);
    }
  }
};

}  // namespace

namespace {

// The frame's top-level structure, built from the stream's instances (the scene's facts), before the scene's pass; and the check picture when a view is set. `check` has made sure the executor has the ray-traced world.
void recordRayTracing(RayTraceScene& rt, RtDebugPass* debug, RtDebugView view, rhi::CommandList& cl, const CommandStream& stream, const SceneTargets& targets, unsigned slot) {
  rt.record(cl, stream.rayTracing, slot);
  if (view != RtDebugView::None) debug->record(cl, rt, slot, stream.frame, view, targets.width, targets.height);
}

// The ray-traced reflection variant reads where the ray-tracing set is from the lit constants' `rtSet` (`LG_RT_PADDING`; the next word, the owner, is the frontend's), written into the slot's upload copy after the stream's
// (the stream, and so its hash, are untouched).
void tagLitConstantsForRays(const FrameSlot& frame, std::size_t count, std::uint32_t rtHeapBase) {
  const std::uint32_t word = rtHeapBase + 1;
  for (std::size_t i = 0; i < count; ++i) std::memcpy(frame.constants->mapped() + i * sizeof(LitConstants) + LG_RT_PADDING, &word, sizeof word);
}

}  // namespace

core::Status Executor::beginFrame(const CommandStream& stream, const SceneTargets& targets, unsigned slot) {
  Impl& m = *impl_;
  if (auto s = check(stream); !s.ok()) return s;
  if (slot >= m.slots.size()) return core::failed("frame slot " + std::to_string(slot) + ", and the executor has " + std::to_string(m.slots.size()));
  if (stream.frame.renderWidth != targets.width || stream.frame.renderHeight != targets.height) {
    return core::failed("the stream was built for " + std::to_string(stream.frame.renderWidth) + "x" + std::to_string(stream.frame.renderHeight) + " and the targets are " + std::to_string(targets.width) + "x" +
                        std::to_string(targets.height));
  }
  uploadFrame(m.slots[slot], stream);
  return core::done();
}

core::Status Executor::record(rhi::CommandList& cl, const CommandStream& stream, const SceneTargets& targets, unsigned slot) {
  if (auto s = beginFrame(stream, targets, slot); !s.ok()) return s;
  return recordPart(cl, stream, targets, slot, wholeScene());
}

namespace {

// What the depth is to the first pass of `part` that draws: attached (a depth buffer to test against) or a texture (the halos' and the glares' passes), as the pass loop would have left it before that pass.
bool depthAttachedAtStart(const CommandStream& stream, const ScenePart& part) {
  for (std::size_t p = part.begin.pass; p < kPassCount && p <= part.end.pass; ++p)
    if (!drawsOfPart(stream, part, p).empty()) return !readsDepthAsTexture(kPassInfo[p].shading);
  return true;
}

}  // namespace

core::Status Executor::recordPart(rhi::CommandList& cl, const CommandStream& stream, const SceneTargets& targets, unsigned slot, const ScenePart& part) {
  Impl& m = *impl_;
  FrameSlot& frame = m.slots[slot];
  const RayTracingFrame& rays = stream.rayTracing;
  if (rays.on && !(part.first() && part.last())) core::contractViolation("a stream with ray tracing on is recorded as one part: its passes interrupt the scene's pass inside one list (planSceneParts)");
  if (part.first()) {   // the frame's own start: the character's table, the depth the halos read, the ray-traced structures (the parts after it find them made, in the lists before)
    bindCharacter(cl, m.gpu, m.skin, frame, stream, slot);
    frame.set->set(SCENE_SLOT_DEPTH, targets.depth.get());   // the halos and the glares read it (this slot's set: the caller has made sure the GPU is done with the slot's last frame)
    if (rays.on) recordRayTracing(*m.rt, m.debug.get(), m.debugView, cl, stream, targets, slot);   // (nothing is recorded, made or called when ray tracing is off)
  }
  if (rays.on && rays.reflections && m.pipelines.rtReflectionSteps.empty()) core::contractViolation("a frame asks for ray-traced reflections and the executor has no reflection pipelines (enableRayTracing with reflections was not called)");
  const bool rayReflections = rays.on && rays.reflections;
  const bool rayShadows = rays.on && rays.shadows;
  const bool objectsLit = m.objectLighting(rays);   // RT lighting L3: the car-shaded passes take the objects' light (the probes, the sun's ray, the lamps)
  if (objectsLit && part.first()) {
    // The probes: one for every transform a lit object draw uses, in ascending order (a deterministic list), traced against the finished structure of this frame, before the scene's pass.
    m.probeTransforms.clear();
    std::array<bool, kMaxTransforms> seen{};
    for (std::size_t p = 0; p < kPassCount; ++p) {
      if (!usesObjectLight(kPassInfo[p])) continue;
      for (const Draw& draw : stream.draws[p]) seen[draw.transform] = true;
    }
    for (std::uint32_t t = 0; t < kMaxTransforms; ++t) {
      if (seen[t]) m.probeTransforms.push_back(t);
    }
    m.objectLight->recordProbes(cl, *m.rt, slot, frame.set->baseIndex() + SCENE_SLOT_TRANSFORMS, *m.lightStream, m.probeTransforms);
  }
  if (rayReflections || objectsLit) {   // the environment pass's pixel shader reads the structure's triangles; the objects' light variant reads the structure, the probes and the lamps
    tagLitConstantsForRays(frame, stream.constants.size(), m.rt->set(slot).baseIndex());
    cl.use(&m.rt->vertices(), rhi::UseVertex | rhi::UseShaderRead);
    cl.use(&m.rt->indices(), rhi::UseIndex | rhi::UseShaderRead);
    if (m.lightStream) cl.use(m.lightStream.get(), rhi::UseVertex | rhi::UseShaderRead);   // (RT lighting: a reflection ray that hits the course reads its baked light; the course draws read it as a vertex buffer)
  }
  cl.beginScope(kScenePassName);  // the GPU time, a PIX event and a Tracy zone; the frame log's scene column (render/present/plan/frame_log.h)
  cl.use(targets.colour.get(), rhi::UseRenderTarget);
  cl.use(targets.motion.get(), rhi::UseRenderTarget);
  cl.use(targets.reactive.get(), rhi::UseRenderTarget);
  rhi::Texture* lightTarget = objectsLit ? &m.lightTargetFor(targets.width, targets.height) : nullptr;   // (RT lighting L4)
  if (lightTarget != nullptr) cl.use(lightTarget, rhi::UseRenderTarget);
  if (part.first()) cl.use(targets.depth.get(), rhi::UseDepthStencil);   // (a later part's `resume` moves the depth from where the part before left it)
  // (The depth's state when a part ends depends on which passes had draws: no exit state is promised, the next pass that reads the depth declares its own `use`.)
  PassRecorder recorder(cl, targets, m.gpu, m.pipelines, frame);
  // (the stream says which of the game's shadow volumes the ray-traced shadow replaces: the frame builder left the others in; with no sun, in a tunnel, it left them all)
  const bool rayShadowsDrawn = rayShadows && rays.sunOn;
  if (rayReflections) recorder.reflectionSteps = &m.pipelines.rtReflectionSteps;
  recorder.lightTarget = lightTarget;
  if (objectsLit) {
    recorder.objectSteps = &m.pipelines.rtObjectSteps;
    if (rayReflections) {
      if (m.pipelines.rtObjectReflectSteps.empty()) core::contractViolation("a frame asks for ray-traced reflections with RT lighting and the executor has no reflection pipelines of the objects' light");
      recorder.objectReflectSteps = &m.pipelines.rtObjectReflectSteps;
    }
  }
  if (rays.on && m.lightStream && m.lighting) {   // RT lighting (L2a): the course's baked light
    recorder.lightingSteps = &m.pipelines.rtLightingSteps;
    recorder.lightingFactors = &m.lighting->albedoFactor;
    recorder.lightBinding = {m.lightStream.get(), 0, static_cast<std::uint32_t>(m.lightStream->bytes()), kRtLightStreamStride};
  }
  const std::uint32_t depthIndex = frame.set->baseIndex() + SCENE_SLOT_DEPTH;
  const auto sunPass = [&] {
    if (!m.shadowPass) m.shadowPass = std::make_unique<RtShadowPass>(m.device, kSceneColourFormat, kSceneReactiveFormat);
    m.shadowPass->record(cl, *m.rt, slot, stream.frame, rays.sun, *targets.colour, *targets.reactive, *targets.depth, depthIndex, targets.width, targets.height);
  };
  // RT lighting L3: the objects shade themselves (their own sun ray, which counts every object), so the sun pass runs before the props are drawn: the depth then holds only the course, and the pass darkens the course
  // under an object's shadow and never an object a second time (docs/status/rt/l3.md).
  const bool sunBeforeObjects = rayShadowsDrawn && objectsLit;
  if (sunBeforeObjects) {
    recorder.raySunFirst = [&] {
      cl.endScope();
      sunPass();
      cl.beginScope(kScenePassName);
    };
  }
  // RT lighting L4: once the cars' bodies are drawn (the slot of the game's shadow volume) the cars' lights and the lamps' shadows from objects are added to what the scene's pixels stored (rt_dynamic.hlsl).
  if (objectsLit && !m.dynamicPass) core::contractViolation("a frame says its objects are lit by RT lighting and the executor made no dynamic light pass at the load");
  const bool dynamicDrawn = objectsLit && (!rays.lights.empty() || !m.lighting->lamps.lamps.empty());
  if ((rayShadowsDrawn && !sunBeforeObjects) || dynamicDrawn) {
    recorder.rayPasses = [&] {
      cl.endScope();
      if (rayShadowsDrawn && !sunBeforeObjects) sunPass();
      if (dynamicDrawn) m.dynamicPass->record(cl, *m.rt, slot, stream.frame, static_cast<std::uint32_t>(rays.lights.size()), &m.lighting->lamps, *targets.colour, *targets.reactive, *lightTarget, *targets.depth, depthIndex, targets.width, targets.height);
      cl.beginScope(kScenePassName);
    };
  }
  if (part.first()) recorder.begin(m.fill, stream);
  else recorder.resume(depthAttachedAtStart(stream, part));
  recorder.recordPasses(stream, part);
  cl.endScope();
  return core::done();
}

}  // namespace kamata::render
