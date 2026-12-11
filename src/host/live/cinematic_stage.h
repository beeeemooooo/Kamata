#pragma once
// The opening cinematic's scene, loaded behind the logo (the first) and again in the cinematic's own wait (docs/status/k8/memory.md P4 and 8.9, owner 2026-11-24: load when the original game does it), dropped after it plays (`host::CinematicSource`, driven by `host::AttractScenes`, `host::LogoFlowScreen` and `host::LoadingFlowScreen`). The game
// loads the attract's pack at each of its entries (`0x23DC98`, set up by `0x23DF50`) into memory the demo race and the menus use in between; ours keeps the cinematic's recorder (its targets and its cards'
// pass) and moves only its scene: the city is loaded on another thread (`host::BackgroundLoad`: the stage's `Loader`, `loadCinematicScene` in the window) and staged there (`render::StagedScene`), its copies
// submitted a slice a tick behind the logo or in the wait (neither draws 3D), and put in place as soon as all are submitted. The first scene is the stage's first load, from the boot (`first` null), with the pictures made with no scene. A dropped scene, and a load dropped or done and
// not taken, are freed on tasks of their own. Nothing here waits for the GPU on the drawing thread but `finish` of a load the wait had to join.
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "assets/hud/hud_art.h"
#include "core/clock.h"
#include "core/outcome.h"
#include "host/background_load.h"
#include "host/cinematic_scene.h"
#include "host/cinematic_source.h"
#include "host/live/cinematic_pictures.h"
#include "render/execute/executor.h"
#include "render/frontend/settings.h"
#include "rhi/gpu.h"
#include "ui/cinematic/cinematic_plan.h"

namespace kamata::host::live {

class CinematicStage final : public CinematicSource {
 public:
  // Loads the city on the loader's thread (any thread; the window's: `loadCinematicScene` over the disc).
  using Loader = std::function<core::Outcome<std::unique_ptr<CinematicScene>>()>;
  // `first` is the scene in place, drawn by `pictures` (null: none yet, as the window's, which calls `load` at the boot; `pictures` was then made with no scene). `holdLateLoad`: `poll` says "not ready" while a load is not in place (a run played by hand: the wait holds its last picture); a reproducible run passes
  // false and `finish` joins it. `device` and `pictures` outlive the stage.
  CinematicStage(rhi::Device& device, CinematicPictures& pictures, std::unique_ptr<CinematicScene> first, Loader loader, bool holdLateLoad);
  ~CinematicStage();
  CinematicStage(const CinematicStage&) = delete;
  CinematicStage& operator=(const CinematicStage&) = delete;

  void load() override;
  void release() override;
  bool poll(bool held) override;
  core::Status finish() override;
  bool inPlace() const { return current_ != nullptr; }   // (the tests')
  bool handingOver() const { return handingOver_; }      // the copies are all submitted and the swap is going on, a step a poll (the tests')
  std::size_t freeing() { return load_.freeing(); }      // the freeing tasks not done yet (the tests')

  // The bytes a slice of the scene's copies moves on each tick (about 1 ms of GPU time on the owner's PC; the city's 1.2 GB in some 80 ticks, of the logo's 330 or the cinematic's 19-tick wait and the ticks held after it).
  static constexpr std::uint64_t kSliceBytes = 16u << 20;
  // The copy ring's rounds a held tick waits for its room (as `RecorderSceneGpu::kHeldWaits`: the ticks, and the sound they write, go on while the picture is held).
  static constexpr std::uint32_t kHeldWaits = 1;

 private:
  struct Loaded {
    std::unique_ptr<CinematicScene> scene;
    std::unique_ptr<render::StagedScene> staged;   // over `scene`'s frames: destroyed first
    CinematicPictures::ScenePrep prep;             // what the loader's thread made ahead for the swap (the cards' pictures, the character's skin pass)
  };
  void takeFinishedLoad();     // the load's result, once it is done
  core::Status place();        // the staged scene in place at once (its copies all submitted, or submitted now), the steps left run here
  void placed();               // the handover is done: the scene is in place, what it leaves is freed on tasks

  rhi::Device& device_;
  CinematicPictures& pictures_;
  std::unique_ptr<CinematicScene> current_;   // in place (null while dropped)
  Loader loader_;
  bool holdLateLoad_;
  render::RetireOnDrop ring_;   // the placed scene's copy ring, kept until the scene is dropped (`StagedScene` `keepRing`), used again by the next load, retired with the stage
  bool handingOver_ = false;   // `loaded_`'s scene is being put in place, a step a poll (`CinematicPictures::stepReplace`)
  std::optional<core::Outcome<Loaded>> loaded_;
  BackgroundLoad<Loaded> load_;   // last: joined first
};

// What the window holds of the opening cinematic: its plan, its pictures (over no scene yet) and the stage whose first load is already running (`startCinematic`).
struct CinematicLive {
  ui::CinematicPlan plan;
  std::unique_ptr<CinematicPictures> pictures;
  std::unique_ptr<CinematicStage> stage;   // after the pictures it draws through: released before them
};

// Makes the plan (0.01 s, from the disc at `disc`), the pictures of a `width` x `height` window over `sheets` (any HUD art: the first scene brings its own) and the stage, and starts the first city's load on `threads`
// threads, to be polled by the logo (`LogoFlowScreen`) and put in place at its end. Fails, saying why, when the plan cannot be made. `device`, `sheets`, `clock` and `textureEncoder` (the run's encoder of the city's
// textures, for `settings.textureCompression`) must outlive the result.
core::Outcome<CinematicLive> startCinematic(rhi::Device& device, const std::string& disc, std::span<const assets::HudSheet> sheets, const render::Settings& settings, unsigned threads, std::uint32_t width, std::uint32_t height,
                                            const core::Clock& clock, bool holdLateLoad, CharacterSkinPolicy characterSkinPolicy, render::AntiAliasing antiAliasing, render::TextureEncoder* textureEncoder);

}  // namespace kamata::host::live
