#pragma once
// The frontend as the host holds it (K3 plan 3.4): the scene made once from the loader's assets, the frame history carried from frame to frame, and the frame's index counted.
// `build` is `render::buildFrame` over the two ticks' facts and an alpha; what the frames are recorded to (an offscreen target, a swap chain) is another piece's. It includes
// no graphics API and no simulation record.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <vector>

#include "assets/hud/hud_art.h"
#include "assets/render_assets.h"
#include "core/outcome.h"
#include "render/frontend/character_tick.h"
#include "render/frontend/rt_lighting.h"
#include "render/frontend/texture_filtering.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/frame_history.h"
#include "render/frontend/frame_views.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/menu_floor_frame.h"
#include "render/frontend/prepare_scene.h"
#include "render/frontend/rt_frame.h"
#include "render/frontend/scene.h"
#include "render/frontend/settings.h"
#include "render/frontend/texture_crop_stats.h"
#include "render/texture_codec/scene_compression.h"
#include "view/cinematic_frame.h"
#include "view/view_facts.h"

namespace kamata::host {

// What a scene's texture compression needs from where it is loaded (`FrameBuilder::compressTextures`): whether the frames' device samples BC7, and the run's encoder on the GPU (it outlives every
// load that uses it: host/live/device_support.h `textureEncoderFor`; null: the textures are encoded on the processor).
struct TextureCompressionLoad {
  bool deviceSamplesBc7 = false;
  render::TextureEncoder* encoder = nullptr;
};

class FrameBuilder {
 public:
  // Prepares the scene (`render::prepareScene`: the textures expanded, the ids assigned) and keeps the HUD's art for the 2D layer of each frame. Fails with its message.
  // `menuFloor`: the scene also holds the material of the menus' floor tiles (a menu set's only). `character`: the opening cinematic's parts, lent for the call (its scene's static rows are made from them); null elsewhere.
  static core::Outcome<std::unique_ptr<FrameBuilder>> make(const assets::RenderAssets& assets, assets::HudArt hudArt, const render::Settings& settings, render::MipRule rule, bool menuFloor = false,
                                                           const assets::CinematicCharacter* character = nullptr);
  // What the scene's preparation did to its textures (`render::TextureCropStats`, docs/status/k8/memory.md P1): the race's load line says it (`describeLoad`), and `kamatatool cinematic-frame`
  // the cinematic's.
  const render::TextureCropStats& textureCrops() const { return crops_; }

  // The next frame, between `previous` and `current` by `alpha` (0 to 1), with the 2D layer of the HUD for `current.hud` (render/hud: the layout and its quads). The stream stays valid until the next call. A refused frame leaves
  // the history and the index as they were. The result is null, with no frame built, while `current` has no camera (the intro's, which is K6's: `view::CameraFacts` without a field
  // of view); a `previous` with none (the first tick of a camera) is taken as `current`, so that the first picture is a cut and not an interpolation from nothing.
  core::Outcome<const render::CommandStream*> build(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha);
  // The frame of a race's tick pair, view 0 alone (the whole picture): what the tools that hash one view's stream take. `previous` and `current` are the race session's. Refused for a frame with no view.
  [[nodiscard]] core::Outcome<const render::CommandStream*> build(const view::FrameFacts& previous, const view::FrameFacts& current, float alpha) {
    if (previous.viewCount < 1 || current.viewCount < 1) return core::Outcome<const render::CommandStream*>::failure("a frame with no view has no view 0 to build");
    return build(previous.views[0], current.views[0], alpha);
  }
  // The frame of a race's tick pair as the picture is drawn (K6 H1a): a stream for each view of `current`, each built for its viewport's size in whole pixels of the render size (one view fills it, and its stream is
  // `build`'s above) and with a history of its own. `count` is 0, with nothing built, while `current` has no camera. The streams stay valid until the next call. A refused frame leaves the history and the index as they were.
  core::Outcome<render::FrameViews> buildViews(const view::FrameFacts& previous, const view::FrameFacts& current, float alpha);
  // The same frame with a 2D layer of the caller's (a screen that is not the race and has no HUD: the opening cinematic's bars and flash, D873) in place of the HUD's, and the opening cinematic's character when it has one (D875)
  // or the menus' car scene's floor (K8 R1 part 2) and, in a turntable's frame, the sweep's second matrix (`render::FrameInputs::turntableSweep`).
  core::Outcome<const render::CommandStream*> build(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha, const render::Layer2d& layer, render::CharacterTick* character = nullptr, const render::Layer2d* preGradeLayer = nullptr,
                                                         const render::MenuFloorFrame* menuFloor = nullptr, const core::Mat4* turntableSweep = nullptr,
                                                         const std::vector<view::CinematicParticle>* cinematicParticles = nullptr);

  // The same frame of a picture that has a history of its own (the second slot, the split screen's view 1: a menu scene never splits): the status report's dissolve builds its first shot with this and its second with
  // `build`, so that neither is a cut of the other. It uses the same frame index as that picture and leaves it alone, and its stream is the second slot's (valid until the next call of this). The two pictures are drawn by two recorders, each with the history of its own.
  core::Outcome<const render::CommandStream*> buildSecondPicture(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha, const render::Layer2d& layer, const render::MenuFloorFrame* menuFloor,
                                                                 const core::Mat4* turntableSweep = nullptr);

  // The frames from now on are drawn at `width` x `height` pixels (a resized window). The history is dropped: the next frame is a cut, as the recorder's is after its own resize.
  void setRenderSize(std::uint32_t width, std::uint32_t height);
  // The frames from now on enlarge the letterboxed picture by `fill` (render/frontend/screen_fill.h; the opening cinematic's in the window). A change drops the history, as a resize does; the same fill keeps it.
  void setScreenFill(const render::ScreenFill& fill);

  // The scene's pictures are on the GPU (a recorder was made with the scene, or the scene was staged): their CPU texels are released, their sizes and levels kept, so that the builder holds what the frames read and
  // no copy of what the GPU holds (a race's pictures are about 1.3 GB of RGBA8: docs/status/k8/memory.md). The scene cannot be uploaded again after this (`render::StagedUpload` refuses a level without its
  // texels); today no path uploads or stages a builder's scene twice. Nothing the frames build reads a texel.
  void releaseTexels();
  // `releaseTexels` without the freeing: the texels are moved out (cheap) and handed back, to be destroyed on a task of their own (freeing 1.2 GB of them took 9 ms on the drawing thread).
  struct Texels {
    std::vector<std::vector<std::uint32_t>> texels;   // RGBA8 levels'
    std::vector<std::vector<std::uint8_t>> bytes;     // compressed levels' blocks and alpha planes
  };
  Texels takeTexels();

  std::uint32_t frames() const { return frameIndex_; }       // the frames built
  const render::Scene& scene() const { return scene_; }       // what the executor uploads
  const render::Settings& settings() const { return settings_; }  // what the frames are drawn with
  const assets::HudArt& hudArt() const { return hudArt_; }    // what the HUD's pass uploads
  // The ray-tracing options of this scene, decided once by its load (`render::chooseRayTracing`; K9): off until `decideSceneLoad` is called (a menu's or the title's builder never is), then the frames carry the record.
  // Set before the first frame is built, with the same options the scene's GPU side is made with.
  const render::RtOptions& rayTracing() const { return rayTracing_; }
  const std::shared_ptr<const render::RtGeometryTable>& rayTracingTable() const { return rtTable_; }   // null when ray tracing is off
  // Decides and keeps the options from the builder's settings and scene and the device's ray-query support; returns them. `downgrade` (null: none) says why a player's request was turned off.
  render::RtOptions decideSceneLoad(bool deviceHasRayQuery, const char** downgrade = nullptr);
  // The player's texture filtering alone (`render::prepareTextureFiltering`; nothing when `settings().textureFiltering` is off): what `decideSceneLoad` runs first, and what a menus' scene (no course, no ray tracing) calls before it is uploaded.
  void prepareTextureFiltering();
  // The scene's textures compressed (`render::compressSceneTextures`, through `load.store`; nothing when `settings().textureCompression` is off, and a line saying so when the device cannot sample
  // BC7): the last step of a scene's preparation, after `decideSceneLoad` or `prepareTextureFiltering` (each reader of the RGBA8 texels has run) and before the upload.
  void compressTextures(const TextureCompressionLoad& load);
  const std::optional<render::SceneCompressionStats>& textureCompressionStats() const { return compression_; }   // what it did (none: it was off)
  // RT lighting (L2a): the viewer's light at the start line, from which the sun is derived at load (before any frame); set by the race's preparation, read by `decideSceneLoad`. Not set: no sun at load.
  // RT lighting (L2b): the material class of every texture of the scene (the runtime table: signals and labels), for the class factors; not set: the signals alone.
  void setTextureClasses(std::vector<render::MaterialClass> classes) { textureClasses_ = std::move(classes); }
  void setStartLight(const view::LightFacts& light) { startLight_ = light; }
  // RT lighting, tunnels: the course's nodes as the game's tunnel table sees them (the race's preparation); not set: no tunnel is known.
  void setTunnelNodes(std::vector<render::RtTunnelNode> nodes) { tunnelNodes_ = std::move(nodes); }
  const render::RtSceneState& rayTracingState() const { return rtState_; }   // (the sun check reads what the first frame chose)
  const std::optional<render::TextureFilteringStats>& textureFilteringStats() const { return filtering_; }   // what the load's texture filtering did (none: it was off)
  std::uint64_t mipBytes() const { return mipBytes_; }   // what the load's mip levels (ray-traced reflections, texture filtering) added to the scene's pictures (0: none were made)
  std::uint32_t skipped() const { return skipped_; }         // the calls that had no camera

 private:
  core::Outcome<render::FrameViews> buildSplit(const view::FrameFacts& previous, const view::FrameFacts& current, float alpha);
  core::Status buildView(std::uint32_t index, const view::ViewFacts& before, const view::ViewFacts& now, float alpha, const render::PictureRect& rect, const render::FrameHistory& history);
  core::Outcome<render::Layer2d> hudLayerOf(const view::ViewFacts& facts) const;
  core::Outcome<render::Layer2d> hudLayerOf(const view::ViewFacts& facts, std::uint32_t width, std::uint32_t height) const;   // for a picture of that size (a split view's)
  FrameBuilder(render::Scene scene, const render::TextureCropStats& crops, assets::HudArt hudArt, const render::Settings& settings)
      : scene_(std::move(scene)), crops_(crops), hudArt_(std::move(hudArt)), settings_(settings) {}

  render::Scene scene_;
  render::TextureCropStats crops_;   // what the scene's texture crop did (`textureCrops`)
  assets::HudArt hudArt_;
  render::Settings settings_;
  render::RtOptions rayTracing_;   // off unless the load chose it
  std::shared_ptr<const render::RtGeometryTable> rtTable_;   // the table of that choice, for the GPU side (made once)
  std::uint64_t mipBytes_ = 0;
  std::optional<render::TextureFilteringStats> filtering_;
  std::optional<render::SceneCompressionStats> compression_;
  std::optional<view::LightFacts> startLight_;
  std::vector<render::RtTunnelNode> tunnelNodes_;
  std::vector<render::MaterialClass> textureClasses_;
  render::RtSceneState rtState_;   // RT2: the occluder and course kind of that choice, and the race's fixed sun (the frames' first that has one writes it)
  render::FrameHistory history_;
  render::CommandStream stream_;
  render::FrameHistory secondHistory_;   // view 1's (the split screen's)
  render::CommandStream secondStream_;
  // The stream before each of those (its picture is drawn, nothing reads it): the next frame is built into its vectors' capacity (`render::FrameInputs::spare`), so that a stream's megabytes are not allocated and
  // faulted in again every picture. Its contents are never read.
  render::CommandStream spareStream_, spareSecondStream_;
  std::array<render::CommandStream, view::kMaxViews> built_;   // a split frame's streams and histories until every view has been built (members: a history holds a view's facts, some 187 KB: never on the stack)
  std::array<render::FrameHistory, view::kMaxViews> nextHistory_;
  std::uint32_t lastViews_ = 1;          // the views of the last frame built: a change of count is a cut of every view
  std::uint32_t frameIndex_ = 0;
  std::uint32_t skipped_ = 0;
};

}  // namespace kamata::host
