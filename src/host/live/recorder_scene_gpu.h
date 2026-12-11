#pragma once
// A scene on the GPU for the stages that load races at run time (the demos in turn, the player's races) (`host::SceneGpu`, D813): the scene is staged on the loader thread (`render::StagedScene`: resources, staging, pipelines) and put in place of the
// demo recorder's at the wait's end, on the thread that draws, with no wait for the GPU.
//
// The player's races also swap the HUD's pictures (playtest 2 A: each course has its own map in `HudArt`, so the Grand Prix's round 2 has other sheets than round 1; until 2026-11-21 the stage refused such a race and
// the run ended): a recorder made with its HUD art compares each staged race's sheets with the ones in place and, when they differ, uploads the new ones at the commit and puts them in place with the scene, whole
// or not at all. That upload is the one GPU wait of a swap (one copy list of a few sheets, waited for on the drawing thread at the end of the race's black wait; only when the sheets differ): staging the sheets on
// the loader thread as the scene is would need `uploadPictures` off the drawing thread, which the RHI does not promise. The demos' recorder is made without (no HUD art): no demo draws the HUD (mode 8),
// so its sheets stay the ones it was made with (the default race's).
#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <type_traits>

#include "assets/hud/hud_art.h"
#include "core/hash.h"
#include "core/memory_failure.h"
#include "host/scene_gpu.h"
#include "host/frame_builder.h"
#include "host/ray_tracing_load.h"
#include "render/frame/frame_recorder.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

class RecorderSceneGpu final : public SceneGpu {
 public:
  // `recorder` is the one the scene is put in; it and `device` outlive this object. `hudArt`: the HUD art whose sheets the recorder was made with, for a recorder whose races swap them too (the player's; read
  // here, not kept); null: the HUD is never swapped. `textureEncoder`: the run's encoder of the races' textures (host/live/device_support.h; it outlives this object; null: on the processor).
  RecorderSceneGpu(rhi::Device& device, render::FrameRecorder& recorder, const assets::HudArt* hudArt, render::TextureEncoder* textureEncoder)
      : device_(device), recorder_(recorder), swapsHud_(hudArt != nullptr), hudHash_(hudArt != nullptr ? hashOf(hudArt->sheets) : 0), textureEncoder_(textureEncoder) {}

  bool rayQuery() const override { return device_.caps().rayQuery; }
  TextureCompressionLoad textureCompression() const override { return {device_.supports(rhi::Format::BC7, rhi::FormatSample), textureEncoder_}; }

  // Every call that reaches the device is guarded by `memoryChecked`: the video memory running out is a load given up (`core::OutOfMemoryError`), told apart from the other failures, which keep their own type; a lost device is a
  // `core::DeviceLostError`, which ends the run (never a load's failure text).
  std::unique_ptr<PreparedScene> prepare(const FrameBuilder& frames) override {
    return memoryChecked([&]() -> std::unique_ptr<PreparedScene> {
      auto staged = std::make_unique<Staged>(device_, frames.scene(), frames.rayTracing(), frames.rayTracingTable());   // (the ray-traced world is made with the scene when the race's load chose it, K9)
      if (swapsHud_) {   // (the loader's thread: the hash of a few sheets; `hudHash_` is the drawing thread's alone)
        staged->hud = &frames.hudArt();   // the race's frame builder outlives the commit (the stage commits before it takes the race)
        staged->hudHash = hashOf(frames.hudArt().sheets);
      }
      return staged;
    });
  }
  bool upload(PreparedScene& prepared, std::uint32_t slices) override {
    return memoryChecked([&] {
      render::StagedScene& scene = static_cast<Staged&>(prepared).scene;
      if (slices == 0) recorder_.uploadRest(scene, kHeldWaits);
      else recorder_.uploadSlice(scene, std::max<std::uint64_t>(kSliceBytes, scene.bytes() / slices));
      if (!scene.copiesSubmitted()) return false;
      // The ray-traced world's builds, in slices with no wait (K9 RT2), once the copies are in: a tick records a couple of milliseconds of them, so that the swap with ray tracing on costs what it does off (a race with none
      // has nothing to do here and says true at once).
      return recorder_.stepRayTracing(scene, kRtSliceMs);
    });
  }
  void retire() override { recorder_.dropScene(); }
  void prepareViews(std::span<const render::PictureRect> rects) override {
    memoryChecked([&] { recorder_.prepareViews(rects); });
  }
  // The scene, and the HUD's sheets when they differ: the sheets are uploaded first (a failure leaves the recorder as it was), the scene replaced, then the sheets put in place (no failure).
  void commit(PreparedScene& prepared) override {
    memoryChecked([&] {
      Staged& staged = static_cast<Staged&>(prepared);
      std::shared_ptr<const render::HudSheets> sheets;
      if (staged.hud != nullptr && staged.hudHash != hudHash_) sheets = recorder_.makeHudSheets(staged.hud->sheets);
      recorder_.replaceScene(staged.scene);
      if (sheets) {
        recorder_.useHudSheets(std::move(sheets));
        hudHash_ = staged.hudHash;
      }
    });
  }

 private:
  // Runs `body`; a refused allocation of video memory (`rhi::Error::outOfMemory`) is thrown again as `core::OutOfMemoryError`, which the load's outcome carries as its kind (core/memory_failure.h). Anything else passes.
  template <class Body>
  static auto memoryChecked(Body&& body) -> std::invoke_result_t<Body> {   // (not `decltype(auto)`: clang-cl 19 cannot compile that over a lambda's prvalue)
    try {
      return body();
    } catch (const rhi::Error& e) {
      if (e.deviceLost) throw core::DeviceLostError(e.what(), e.lossReport ? *e.lossReport : std::string());   // the end of the run: the loads above this boundary let it through (`RaceSwap`)
      if (e.outOfMemory()) throw core::OutOfMemoryError(e.what());
      throw;
    }
  }

  struct Staged final : PreparedScene {
    Staged(rhi::Device& device, const render::Scene& scene, const render::RtOptions& rayTracing, std::shared_ptr<const render::RtGeometryTable> table) : scene(device, scene, render::kTextureRingBytes, false, nullptr, rayTracing, std::move(table)) {}
    render::StagedScene scene;
    const assets::HudArt* hud = nullptr;   // the race's HUD art, for a recorder that swaps it
    std::uint64_t hudHash = 0;
  };
  // The texels of the HUD's pictures and their sizes, by value.
  static std::uint64_t hashOf(std::span<const assets::HudSheet> sheets) {
    std::uint64_t hash = core::kFnvOffset;
    for (const assets::HudSheet& sheet : sheets) {
      const std::uint32_t size[2] = {sheet.width, sheet.height};
      hash = core::fnv1a64(size, sizeof size, hash);
      hash = core::fnv1a64(sheet.rgba.data(), sheet.rgba.size(), hash);
    }
    return hash;
  }
  // A held wait's tick (`upload` with 0 slices) takes two of the copy ring's rounds (one wait for its room: about 20 ms of this PC's drawing thread), not all of a race's at once (75 to 100 ms): the ticks go on,
  // and the sound they write (the ring before the device holds about 50 ms), while the black tick is held for some 5 ticks.
  static constexpr std::uint32_t kHeldWaits = 1;
  // At least 8 MB a slice (about 2 ms of GPU time): a small scene takes fewer slices than it is given.
  static constexpr std::uint64_t kSliceBytes = 8u << 20;
  static constexpr double kRtSliceMs = 2.0;   // the CPU time a tick spends recording the ray-traced structures' builds
  rhi::Device& device_;
  render::FrameRecorder& recorder_;
  const bool swapsHud_;      // the player's recorder: the HUD's sheets are swapped with a race whose differ
  std::uint64_t hudHash_;    // of the sheets in place (a recorder that swaps them; the drawing thread's)
  render::TextureEncoder* const textureEncoder_;   // (any thread: the encoder is safe to call from several)
};

}  // namespace kamata::host::live
