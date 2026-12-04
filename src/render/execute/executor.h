#pragma once
// The executor (K3 plan 3.4): records a command stream to the RHI. It holds the scene on the GPU and the pipelines (built when it is made, at first
// start: docs/behaviour/render-execute.md), and `record` appends one frame's passes to a command list the caller owns, into targets the caller owns.
// It decides nothing about the picture: every number it draws with is in the stream, and every resource is found by the stream's logical ids. The
// swapchain, the temporal upscaler and the HUD's pass are R1b's, R4's and R5's: they share the caller's command list and read the targets. The 2D
// layer is carried in the stream and is not drawn here.
#include <cstdint>
#include <memory>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"
#include "render/execute/retire_on_drop.h"
#include "render/execute/scene_parts.h"
#include "render/execute/upload_ring.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/scene.h"
#include "render/raytrace/rt_debug_pass.h"
#include "render/raytrace/ray_trace_scene.h"
#include "render/raytrace/rt_bake.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

struct GpuScene;
struct ScenePipelines;
class CharacterSkinPass;

// A scene's GPU part made away from the frames (docs/behaviour/render-execute.md; D813): its resources and staging, and its pipelines, made on any thread; the copies are recorded and submitted by
// `Executor::replaceScene`, on the submit thread. Throws rhi::Error for a device failure. **`scene` must outlive it, texels and all, until `copiesSubmitted`**: the copies read the texels slice by slice through a
// ring of upload memory (`StagedUpload`), not from a staging copy of the whole scene. **It may be destroyed on any thread**: every GPU object it still holds (the staging, the destinations not taken, the
// pipelines) goes to the device's retire queue (`rhi::Device::retire`, which other threads may call), released on the submit thread after the last copy that used it (at once when none was submitted), so a
// load dropped on its loader thread (`host::BackgroundLoad`) frees nothing of the RHI there.
class StagedScene {
 public:
  // `ringBytes`: the room of the copies' ring (`StagedUpload`; the tests make it small). `keepRing`: the ring (an upload buffer of 128 MiB, whose free in the driver is about 16 ms, stalling the picture that pays it) is not
  // retired when the last copy is submitted, but kept for the caller to take (`takeRing`) and retire when a stall is cheap (a screen that is only held, the scene's end); a ring nobody takes is retired with the scene.
  // `rayTracing`: when enabled, the scene's ray-tracing geometry table is made here, on the loader thread (it reads `scene`), and `Executor::replaceScene` builds the structures from it after the swap (K9 RT1). Default off: nothing is made.
  StagedScene(rhi::Device& device, const Scene& scene, std::uint64_t ringBytes = kTextureRingBytes, bool keepRing = false,
              std::shared_ptr<rhi::Buffer> reusedRing = nullptr,   // `reusedRing`: a kept ring of an earlier scene whose copies the GPU has finished (`RetireOnDrop::takeBuffer`), used when it is big enough
              const RtOptions& rayTracing = {}, std::shared_ptr<const RtGeometryTable> table = nullptr);   // `table`: the geometry table the load already made (`RtChoice::table`), used when it was made for these options (one level of cars); null: made here
  ~StagedScene();
  std::uint64_t bytes() const;   // what the scene's copies move
  // Every copy has been recorded and submitted (`Executor::uploadSlice`): the scene's texels are not read any more (`StagedUpload`'s ring reads them slice by slice until then).
  bool copiesSubmitted() const;
  // The kept ring as a handle that retires it, at the fence of the last copy, when it is dropped (empty: none was asked for, it is already taken, or the copies are not all submitted).
  RetireOnDrop takeRing();
  StagedScene(const StagedScene&) = delete;
  StagedScene& operator=(const StagedScene&) = delete;

 private:
  friend class Executor;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class Executor {
 public:
  // Uploads the scene and builds the pipelines. `frameSlots` is the number of frames the caller keeps in flight: each has its own buffers for the
  // frame's constants and transforms. Throws rhi::Error for a device failure (the adapter cannot do what the renderer needs, a pipeline the driver
  // refuses, a scene that does not fit). The device must outlive the executor.
  Executor(rhi::Device& device, const Scene& scene, unsigned frameSlots = 2);
  ~Executor();
  // Puts another scene in place of the one the executor was made with, with no wait for the GPU (unless the slices before left more than the copy ring has room for: then it waits for the ring's room, slice by
  // slice, until every copy is submitted): the copies of `staged` are submitted, the frames after them see the new scene, and what the old scene owned is
  // given to the device's retire queue, which frees it after the last list that could use it, a few objects at a time. The frame slots keep their buffers and get descriptor sets over the new scene (the caller waits for a slot's last frame before it records into it, as it does without a swap). Submit thread. Throws rhi::Error for a device failure,
  // and the executor is then as it was.
  // A `StagedScene` made with `RtOptions` has its ray-traced world built here, from the staged buffers and before the swap (a failure throws with nothing swapped), waiting for the GPU: the copies and the builds.
  void replaceScene(StagedScene& staged);
  // Puts a scene of nothing in place (no mesh, no texture, one material; made once and kept by the executor), as `replaceScene` does, with no wait: nothing may be drawn until the next `replaceScene`. Submit thread.
  void dropScene();
  // The first half of `replaceScene`, on its own and in slices: records and submits the next `budget` bytes of the staged scene's copies (no wait), so that the GPU does a little each picture while something else is
  // shown. `replaceScene` finishes what is left. Submit thread. Does nothing for a scene whose copies are all submitted.
  void uploadSlice(StagedScene& staged, std::uint64_t budget);
  // The copies `uploadSlice` has not submitted, now: as much as the copy ring has room for, waiting for its room (the GPU passing the slices before) at most `maxWaits` times (by default as often as it must:
  // every copy, for `replaceScene`). A caller whose picture is held anyway (a late load's black tick) takes a few rounds a tick, so that the ticks (and the sound they write) go on. Submit thread.
  void uploadRest(StagedScene& staged, std::uint32_t maxWaits = ~std::uint32_t{0});
  // The ray-traced world's share of the swap, in slices and with no wait (K9 RT2): once every copy is submitted, each call records and submits the builds of as many structures as take `budgetMs` of this thread, then, when
  // the GPU has passed them, the compaction and the frame units. Returns whether there is nothing left (also for a scene with no ray-traced world, and before its copies are all submitted: then it does nothing and
  // says false). `replaceScene` finishes what is left, waiting. Submit thread.
  bool stepRayTracing(StagedScene& staged, double budgetMs);
  // Whether the scene in place has had all its copies finished by the GPU: false for a while after `replaceScene` when the copies were not all done (the picture is then not drawn: a render-side fallback, the
  // simulation never waits on it).
  bool sceneReady() const;
  // The fence value after the last list the executor submitted itself (its scene's copies: `uploadSlice`, `replaceScene`); 0 for none. The frames it records go into its caller's lists.
  std::uint64_t lastSubmit() const { return lastSubmit_; }
  // Its owner (`FrameRecorder::noteGpuDone`) has waited past every list that used it: its destruction makes no device call.
  void noteGpuDone() { gpuDone_ = true; }
  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  // Hands the executor the pass that skins the opening cinematic's character on the GPU (`CharacterSkinPass`, with at least `frameSlots` slots and the scene's character slot count). A stream whose character tick holds
  // parts to skin is then recorded with the pass before the scene's pass and its descriptor entry bound to the pass's table of the frame's slot; a tick with a table (the CPU's) binds the CPU's, so the mode is the
  // stream's, frame by frame. The pass is borrowed: its owner (the host's cache of the check's verdict) outlives the executor, and dropping the pass retires what it holds under the frames in flight; a scene put in place (`replaceScene`, `dropScene`) has none until it is
  // given again. Null: none. A pass with fewer slots than the executor or of another slot count than the scene's is a contract violation (`core::contractViolation`).
  void setCharacterSkin(CharacterSkinPass* pass);

  // Ray tracing (K9 RT1, docs/status/k9/rt1.md), for the scene in place: builds its bottom-level structures (the opaque course as one, each car frame, prop and scenery part; compacted) and a top-level structure per frame slot
  // (`options.enabled`), waiting for the GPU (the load path's: call it at the swap, not in a frame); or drops them (not enabled). Submit thread. Throws rhi::Error for a device failure, an adapter without ray queries, and a
  // scene with nothing to trace; a failure leaves the executor as it was. `scene` must be the one in place (a contract violation otherwise). **After the build the scene's vertex and index buffers are in the states
  // `Vertex | NonPixelRead` and `Index | NonPixelRead` until a draw moves them** (the structures' reads need a shader-read state); a pass that reads them as shader resources declares its own `use`. A scene put in place later (`replaceScene`, `dropScene`) has none unless its `StagedScene` was made with `RtOptions`.
  void enableRayTracing(const Scene& scene, const RtOptions& options, std::shared_ptr<const RtGeometryTable> table = nullptr);   // `table` as for `StagedScene`
  // Whether the scene in place has its ray-traced world, and what building it cost (null when it has none).
  const RtBuildStats* rayTracingStats() const;
  const RtBakeStats* bakeStats() const;   // RT lighting (L2a): what the load's bake of the course's light took; null when the scene in place has none
  // The mip levels of every texture of the scene in place, summed (what the GPU holds: a test of the reflections' mip chains reaching it, K9 RT3).
  std::uint64_t sceneTextureLevels() const;
  // The dev check picture: while a view is set, each frame whose stream carries ray-tracing instances also traces the camera's rays into its structure and draws `view` into `rayTracingDebugPicture()` (the render size,
  // RGBA8; read it with `readTexture`). Not a feature: it proves the structure matches the scene. `None` (the default) records nothing.
  // `Classes` (RT M4) also takes the palette of the scene in place (`rtMaterialPalette`): one colour per material, which goes to the debug pass's own buffer. A scene swap clears it (the material ids change): set it again.
  void setRayTracingDebug(RtDebugView view, std::vector<std::uint32_t> materialPalette = {});
  std::shared_ptr<rhi::Texture> rayTracingDebugPicture() const;

  unsigned frameSlots() const;
  // The number of pipelines made at start (docs/behaviour/render-execute.md: under 50).
  std::size_t pipelineCount() const;
  // Whether the scene in place draws a band pair of a pass state as one step whose pixel shader writes the stencil reference (K10 draw steps: the device allows it and its driver made the pipelines).
  bool stencilFromShader() const;

  // Whether the stream can be recorded: it names only meshes, materials and transforms the scene and the stream have, ranges inside their meshes, and
  // no more transforms than a frame holds.
  core::Status check(const CommandStream& stream) const;

  // Appends the frame's draws to `cl` (which is open, and belongs to the caller): the targets are cleared and drawn into, the passes in the stream's
  // order. `slot` (below `frameSlots`) picks the buffers the stream's constants are written to; the caller makes sure the GPU is done with that slot's
  // last frame. Fails, without touching `cl`, for a stream `check` refuses, a stream built for another render size than the targets', or a bad slot.
  core::Status record(rhi::CommandList& cl, const CommandStream& stream, const SceneTargets& targets, unsigned slot);

  // The same frame in several lists (K10 deck pacing, `planSceneParts`): `beginFrame` checks the stream, the slot and the targets as `record` does and copies the frame's constants, transforms and own geometry to the
  // slot's buffers, once, before the first part; then `recordPart` appends one part of the scene's pass to a list the caller owns and has open, parts in the order `planSceneParts` gave them, each list submitted
  // before the next is recorded or after (a list runs after the ones submitted before it, on the one queue). The first part clears the targets, binds the skin pass's table and records the ray-traced structures;
  // a later part starts from the state the first leaves in the targets (the colours kept, the depth attached or readable as the part's first draw needs: its own `use` moves it from where the part before left it), binds
  // the layout, viewport, scissor and geometry again, and sets each draw's pipeline and states afresh. `part` must be one of a plan of this stream; a stream with ray tracing on is recorded as one part. The caller
  // makes sure the GPU is done with the slot's last frame (as for `record`) and records the parts of one frame without recording another frame's between them. `record` is `beginFrame` and the whole scene as one part.
  core::Status beginFrame(const CommandStream& stream, const SceneTargets& targets, unsigned slot);
  core::Status recordPart(rhi::CommandList& cl, const CommandStream& stream, const SceneTargets& targets, unsigned slot, const ScenePart& part);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  void swapIn(GpuScene&& scene, ScenePipelines&& pipelines, std::uint64_t sceneFence, std::unique_ptr<RayTraceScene> rayTraced = nullptr);   // the shared part of `replaceScene` and `dropScene`
  std::shared_ptr<const GpuScene> empty_;   // the scene of nothing (`dropScene`), made at the first drop
  std::uint64_t emptyFence_ = 0;
  std::uint64_t sceneFence_ = 0;   // the fence value after which the scene in place is whole on the GPU
  std::uint64_t lastSubmit_ = 0;   // `lastSubmit`
  bool gpuDone_ = false;           // `noteGpuDone`
};

}  // namespace kamata::render
