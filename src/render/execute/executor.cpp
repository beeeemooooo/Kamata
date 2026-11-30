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
#include "render/raytrace/rt_scale.h"
#include "render/raytrace/rt_light_pass.h"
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
static_assert(offsetof(LitConstants, rtSet) == LG_RT_PADDING && offsetof(LitConstants, rtOwner) == LG_RT_PADDING + 4);
static_assert(offsetof(LitConstants, lightDirection) == LG_LIGHT_DIRECTION);
static_assert(offsetof(LitConstants, lightColour) == LG_LIGHT_COLOUR);
static_assert(offsetof(LitConstants, ambient) == LG_AMBIENT);
static_assert(offsetof(FrameConstants, background) == FC_BACKGROUND);
static_assert(offsetof(FrameConstants, renderWidth) == FC_RENDER_WIDTH);
static_assert(offsetof(FrameConstants, billboardAxes) == FC_BILLBOARD_AXES);
static_assert(offsetof(FrameConstants, billboardWeight) == FC_BILLBOARD_WEIGHT);
static_assert(offsetof(FrameConstants, previousBillboardAxes) == FC_PREVIOUS_BILLBOARD_AXES);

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
  std::unique_ptr<RtLightPass> lightPass;     // RT2 part 2: the local lights, made at the first frame that has any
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
    s.set = device.createDescriptorSet(SCENE_FIRST_TEXTURE + static_cast<std::uint32_t>(gpu.textures.size()), "scene");
    s.set->setBuffer(SCENE_SLOT_MATERIALS, gpu.materials.get(), gpu.materialCount, kMaterialGpuBytes);
    s.set->setBuffer(SCENE_SLOT_TRANSFORMS, s.transforms.get(), kMaxTransforms, sizeof(ObjectTransform));
    s.set->setBuffer(SCENE_SLOT_LIT, s.constants.get(), kMaxLitConstants, sizeof(LitConstants));
    s.set->setBuffer(SCENE_SLOT_FRAME, s.frame.get(), static_cast<std::uint32_t>(kFrameBytes / 4), 0);
    s.set->setBuffer(SCENE_SLOT_CHARACTER, s.characterTable.get(), std::max(gpu.characterSlots, 1u), sizeof(CharacterVertexGpu));
    for (std::size_t t = 0; t < gpu.textures.size(); ++t) s.set->set(SCENE_FIRST_TEXTURE + static_cast<std::uint32_t>(t), gpu.textures[t].get());
    return s;
  }
};

struct StagedScene::Impl {
  Impl(rhi::Device& d, const Scene& scene, std::uint64_t ringBytes, bool keep, std::shared_ptr<rhi::Buffer> reused, const RtOptions& rayTracing, std::shared_ptr<const RtGeometryTable> table)
      : device(d), upload(d, scene, ringBytes, std::move(reused)), pipelines(makeScenePipelines(d, scene.materials)), keepRing(keep) {
    if (rayTracing.enabled) rtTable = table && rayTracing.carLevels == 1 ? *table : buildRtGeometry(scene, rayTracing.carLevels);
    // The structures are sized and allocated here, on the loader's thread (RT2: the swap on the submit thread then only builds, compacts and makes the units); a scene with nothing to trace, a menu's, has none.
    if (rtTable && !rtTable->structures.empty()) rtPrepared = std::make_unique<RayTraceScene>(RayTraceScene::PrepareOnly{}, d, *rtTable, rtBuffersOf(upload.scene()));
    if (rayTracing.enabled && rayTracing.reflections) makeRtReflectionSteps(d, scene.materials, pipelines);   // the ray-traced reflection variant of the scene shader (K9 RT3)
  }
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

Executor::Executor(rhi::Device& device, const Scene& scene, unsigned frameSlots) : impl_(std::make_unique<Impl>(device, render::uploadScene(device, scene), makeScenePipelines(device, scene.materials))) {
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
  for (const auto& texture : old.gpu.textures) retire(texture);
  for (const auto& pipeline : old.pipelines.owned) retire(pipeline);
  for (const FrameSlot& slot : old.slots) retire(slot.set);   // (the slots' buffers go on in the new scene's slots)
  if (old.rt) old.rt->retire(device, lastUse);   // (the new scene has none until it builds its own)
  fresh->rt = std::move(rayTraced);
  fresh->debug = old.debug;                      // the check picture's pass and its view are the executor's, not the scene's
  fresh->debugView = old.debugView;
  impl_ = std::move(fresh);
  sceneFence_ = sceneFence;   // after the swap has gone through
}

void Executor::enableRayTracing(const Scene& scene, const RtOptions& options, std::shared_ptr<const RtGeometryTable> table) {
  Impl& m = *impl_;
  if (options.enabled && !isSceneOf(m.gpu, scene)) core::contractViolation("Executor::enableRayTracing is given a scene other than the one in place");
  std::unique_ptr<RayTraceScene> made;   // (made before the old one goes: a failure leaves the executor as it was)
  if (options.enabled) made = makeRayTraceScene(m.device, table && options.carLevels == 1 ? *table : buildRtGeometry(scene, options.carLevels), m.gpu, m.slots.size());
  if (options.enabled && options.reflections && m.pipelines.rtReflectionSteps.empty()) makeRtReflectionSteps(m.device, scene.materials, m.pipelines);   // (the ray-traced reflection variant, K9 RT3)
  if (m.rt) m.rt->retire(m.device, m.device.mark());
  m.rt = std::move(made);
}

std::uint64_t Executor::sceneTextureLevels() const {
  std::uint64_t levels = 0;
  for (const auto& texture : impl_->gpu.textures) levels += texture->desc().mips;
  return levels;
}
const RtBuildStats* Executor::rayTracingStats() const { return impl_->rt ? &impl_->rt->stats() : nullptr; }

void Executor::setRayTracingDebug(RtDebugView view) {
  Impl& m = *impl_;
  m.debugView = view;
  if (view != RtDebugView::None && !m.debug) m.debug = std::make_shared<RtDebugPass>(m.device);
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

  // The ray-traced shadow and lights (K9 RT2) run in two places of the scene's pass: the lights' first phase (the course's surfaces) before the course's additive glows, halos and strips, so that a lamp's own glow is not
  // brightened by its own light; and the shadow and the lights' second phase (cars, props, scenery objects) between the car bodies and what the game draws after its shadow volume (the glass, the reflections, the glows,
  // trails, sparks and smoke). At each the scene's pass is ended, the callback records its own passes over the colour and the reactive mask (reading the depth) and ends and begins the scene's scope (the frame log's
  // scene column adds the parts), and the scene's pass goes on, nothing cleared, with its state bound again. Each callback is called once.
  std::function<void()> rayLightsFirst, rayPasses;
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
      if (rayLightsFirst && p == static_cast<std::size_t>(PassKind::CourseGlow2)) interruptFor(rayLightsFirst);   // (before the lamps' glows, whether or not any is drawn)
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
      recordPass(info.shading, draws, reflective ? reflectionSteps : nullptr);
    }
    reflectionScope(false);
    cl.endPass();
  }

  // A shadow is drawn in its own three steps (the volume's front faces, its back faces, the darkening: `ScenePipelines::shadow`), a halo or a glare in its one (`ScenePipelines::overlay`); every other draw as many
  // times as its material's state needs (the pixels that pass its alpha test, the ones that fail it).
  void recordPass(PassShading shading, std::span<const Draw> draws, const std::vector<PassSteps>* materialSteps = nullptr) {
    const auto mode = static_cast<std::uint32_t>(shading);
    StepState state;
    if (materialSteps == nullptr) materialSteps = &pipelines.steps;
    for (const Draw& draw : draws) {
      const PassSteps& steps = shading == PassShading::Shadow ? pipelines.shadow : readsDepthAsTexture(shading) ? pipelines.overlay : (*materialSteps)[static_cast<std::size_t>(draw.material)];
      for (unsigned s = 0; s < steps.count; ++s) recordStep(draw, mode, steps.step[s], state);
    }
  }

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
  if (rayReflections) {   // the environment pass's pixel shader reads the structure's triangles
    tagLitConstantsForRays(frame, stream.constants.size(), m.rt->set(slot).baseIndex());
    cl.use(&m.rt->vertices(), rhi::UseVertex | rhi::UseShaderRead);
    cl.use(&m.rt->indices(), rhi::UseIndex | rhi::UseShaderRead);
  }
  cl.beginScope(kScenePassName);  // the GPU time, a PIX event and a Tracy zone; the frame log's scene column (render/present/plan/frame_log.h)
  cl.use(targets.colour.get(), rhi::UseRenderTarget);
  cl.use(targets.motion.get(), rhi::UseRenderTarget);
  cl.use(targets.reactive.get(), rhi::UseRenderTarget);
  if (part.first()) cl.use(targets.depth.get(), rhi::UseDepthStencil);   // (a later part's `resume` moves the depth from where the part before left it)
  // (The depth's state when a part ends depends on which passes had draws: no exit state is promised, the next pass that reads the depth declares its own `use`.)
  PassRecorder recorder(cl, targets, m.gpu, m.pipelines, frame);
  // (the stream says which of the game's shadow volumes the ray-traced shadow replaces: the frame builder left the others in; with no sun, in a tunnel, it left them all)
  const bool rayShadowsDrawn = rayShadows && rays.sunOn;
  const bool rayLightsDrawn = rayShadows && !rays.lights.empty();
  if (rayReflections) recorder.reflectionSteps = &m.pipelines.rtReflectionSteps;
  const std::uint32_t depthIndex = frame.set->baseIndex() + SCENE_SLOT_DEPTH;
  const auto lightPhase = [&](std::uint32_t phase) {
    if (!m.lightPass) m.lightPass = std::make_unique<RtLightPass>(m.device, kSceneColourFormat, kSceneReactiveFormat);
    m.lightPass->record(cl, *m.rt, slot, stream.frame, static_cast<std::uint32_t>(rays.lights.size()), phase, *targets.colour, *targets.reactive, *targets.depth, depthIndex, targets.width, targets.height);
  };
  if (rayLightsDrawn) {   // phase 0: the course's surfaces, before its glows
    recorder.rayLightsFirst = [&] {
      cl.endScope();
      lightPhase(0);
      cl.beginScope(kScenePassName);
    };
  }
  if (rayShadowsDrawn || rayLightsDrawn) {
    recorder.rayPasses = [&] {
      cl.endScope();
      if (rayShadowsDrawn) {
        if (!m.shadowPass) m.shadowPass = std::make_unique<RtShadowPass>(m.device, kSceneColourFormat, kSceneReactiveFormat);
        m.shadowPass->record(cl, *m.rt, slot, stream.frame, rays.sun, *targets.colour, *targets.reactive, *targets.depth, depthIndex, targets.width, targets.height);
      }
      if (rayLightsDrawn) lightPhase(1);   // phase 1: what was drawn after the glows (cars, props, scenery objects)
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
