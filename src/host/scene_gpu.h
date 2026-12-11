#pragma once
// A race's scene on the GPU, as the stages that load races at run time need it (`host::DemoStage`, D813, and `host::PlayerStage`): the scene is staged away from the frames (resources, staging and pipelines made on the loader's
// thread) and put in place of the recorder's at the swap, on the thread that draws, with no wait for the GPU (but for the HUD's sheets of a player's race whose differ: one short upload, waited for, playtest 2 A). The implementation is `live::RecorderSceneGpu`; the stage turns a failure of either into a failed load.
#include <cstdint>
#include <memory>
#include <span>

#include "host/frame_builder.h"
#include "render/frontend/frame_views.h"

namespace kamata::host {

// What `SceneGpu::prepare` makes of a scene: the implementation's own object, destroyed with the stage's handle (a scene dropped part way is the implementation's to retire safely).
class PreparedScene {
 public:
  virtual ~PreparedScene() = default;
};

// The scene on the GPU of a frame builder, as a stage needs it: made away from the frames, then put in place. Both calls may throw (a device failure) and the stage turns that into a failed load.
class SceneGpu {
 public:
  virtual ~SceneGpu() = default;
  // Whether the device has inline ray queries (DXR 1.1): what the race's load needs for its one ray-tracing decision (`RaceSwap::launch` calls `decideSceneLoadFor` (host/ray_tracing_load.h) with it, K9), made before `prepare`. A scene
  // GPU with no device says no.
  virtual bool rayQuery() const { return false; }
  // What the scene's texture compression needs (`FrameBuilder::compressTextures`, called by `decideSceneLoadFor`): the device's BC7 support and the store of compressed textures. Every scene GPU says
  // (one with no device: neither), so that none forgets the store.
  virtual TextureCompressionLoad textureCompression() const = 0;
  // Any thread. Reads the race's ray-tracing decision (`FrameBuilder::rayTracing()`, made once by the race's load before this call): the scene's GPU side builds the structures exactly when the frames carry the record.
  virtual std::unique_ptr<PreparedScene> prepare(const FrameBuilder& frames) = 0;
  // The thread that draws the frames: submits the next slice of the scene's copies now, with no wait (the old scene is still the one drawn); the slice is the scene's bytes over `slices` (less when the copy ring
  // has no room yet); nothing once all are submitted. Returns whether every copy is submitted (the scene's texels are then not read any more). Nothing here is waited for by the simulation: the swap leaves what
  // is not done to the GPU. `slices` 0: as much as the copy ring takes in a couple of its rounds, waiting on this thread for its room (a wait whose picture is held: a late load's black tick).
  virtual bool upload(PreparedScene& prepared, std::uint32_t slices) = 0;
  // The thread that draws the frames: the swap, of the scene and, for the player's races, of the HUD's pictures when the race's differ (playtest 2 A); whole or not at all.
  virtual void commit(PreparedScene& prepared) = 0;
  // The thread that draws the frames, after `commit`: the pictures the race's split frames will have (`splitViewRects`; none for a one-view race), so that the recorder makes them and their vendor contexts now, in the wait,
  // and not at its first split frame. May throw (a device failure). A scene GPU that does not keep split views ignores it.
  virtual void prepareViews(std::span<const render::PictureRect>) {}
  // The thread that draws the frames: the scene in place is retired (a scene of nothing takes its place, its resources go to the retire queue), for a stage whose race in place will not be drawn again before
  // the next `commit` (docs/status/k8/memory.md P3, P6). May throw (a device failure).
  virtual void retire() = 0;
};

}  // namespace kamata::host
