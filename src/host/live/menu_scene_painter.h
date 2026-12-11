#pragma once
// The game's menus with their 3D scenes (K8 R1, docs/status/k8/r1.md 1.2): one picture is the scene of the tick's requests (`menuViewFacts` over the car set the screen's list asks for, drawn by the frontend and
// `render::FrameRecorder` as the race's and the cinematic's cars are) and then the menus' own 2D layer over it (`render::MenuRecorder`, the existing pass). A tick with no scene request, or whose set is not made, is
// the 2D alone on black as before. The set is built on a worker thread when a screen first names its cars (the car select does from its car loads on, with the engines its loads read, and its last load waits for the set:
// `planState`, docs/status/k8/playtest-2-select.md; D1473): the worker opens a game of its own, reads and lifts the
// cars and stages the scene for the GPU, and the picture that finds it ready swaps it in as the race's swap does (`FrameRecorder::replaceScene`, no wait for the GPU). Until then the pictures are the 2D alone.
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <vector>

#include "core/clock.h"
#include "core/outcome.h"
#include "core/status.h"
#include "host/menu_car_gate.h"
#include "host/menu_car_set.h"
#include "host/menu_data.h"
#include "host/screen_picture.h"
#include "render/frame/dissolve_recorder.h"
#include "render/frame/frame_recorder.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

class MenuScenePainter final : public MenuCarGate {
 public:
  // `aa`: the anti-aliasing of the 3D scenes' recorders. `data` and `twoD` and `device` must outlive the painter. Fails, saying why, when the executable's constants cannot be read. `waitForSets`: a picture that names a set not yet built waits for it (the deterministic pictures
  // of `--menus --shot`); the window never waits.
  // `warmWidth` and `warmHeight` (both above 0): the size of the pictures to come; the scene's recorder (its pipelines and targets, about 25 ms) is made now, at start, and not by the first picture that has a 3D scene.
  static core::Outcome<std::unique_ptr<MenuScenePainter>> make(rhi::Device& device, MenuData& data, render::MenuRecorder& twoD, const core::Clock& clock, unsigned threads, render::AntiAliasing aa, bool waitForSets = false, std::uint32_t warmWidth = 0,
                                                               std::uint32_t warmHeight = 0);
  ~MenuScenePainter();

  // Draws `picture` into `output` (RGBA8, the picture's size) and gives it `finalUse`, with `built` the picture's layer (its `MenuLayers::build` for the output's width: the caller builds it once a tick and
  // gives the same to every picture of the tick). Returns the fence value the GPU reaches. Fails with the stage's message. `newTick`: the picture is a new game tick's (the course card's trail advances only
  // then, K8 U6); a repeat of the last tick's on a faster output passes false.
  core::Outcome<std::uint64_t> draw(const MenuScenePicture& picture, const render::menu::MenuLayerResult& built, rhi::Texture& output, std::uint32_t finalUse, bool newTick = true);
  // The same with the layer handed over when the painter needs it (K10 car selection): `layer` is called once, after the scene's frame is built and before its recording, and may wait for a worker that builds the layer
  // meanwhile (`ScreenPictures`); the painter reads nothing of the layer before that. A picture with a 3D scene then draws the layer into the 2D recorder's HUD target at once (`MenuRecorder::prepare`: the GPU has
  // nothing else to do yet), records the scene, and puts the layer over it (`compose`).
  using LayerSupply = std::function<const render::menu::MenuLayerResult&()>;
  core::Outcome<std::uint64_t> draw(const MenuScenePicture& picture, const LayerSupply& layer, rhi::Texture& output, std::uint32_t finalUse, bool newTick = true);

  // K8 G2 (`MenuCarGate`): Ready when the installed set, whole on the GPU and the one the screen's latest plan names, holds `model` in `slot`; Unavailable when the latest plan's build failed or the slot is past
  // the set's cars; else Waiting. Published by `draw` after its install step, read by the menus' loader answer.
  State carState(std::uint32_t slot, std::uint32_t model) const override;
  // Playtest 2.3 (`MenuCarGate`): Ready when that set also covers the engines of the latest picture's plan (`plan` of `publishReady`), Unavailable when the latest plan failed, else Waiting.
  State planState() const override;

  // K10 deck pacing: the scenes' recorders draw in at most `parts` command lists (`FrameRecorder::setSceneParts`, the race's `--scene-parts`), those already made and every one made after. The weight of a part
  // (`minWeight`) is the race's. A painter is made with one list.
  void setSceneParts(unsigned parts, std::uint32_t minWeight = render::kMinWeightPerPart);
  // The scenes' recorders take their one-picture part from `pool` (`FrameRecorder::shareTargets`, memory audit 2026-12-10 D), those already made and every one made after.
  void shareTargets(std::shared_ptr<render::FrameTargetPool> pool);
  // The player's texture filtering (off at first: a shot or a test run asks for it): the sets built from now on (the next menu scene build, no restart) make their cars and models anisotropic over full mip chains (`MenuCarSet::make`); a set in place keeps what it was built with.
  void setTextureFiltering(bool on) { textureFiltering_ = on; }
  // The player's texture compression, the same way (off at first): the sets built from now on hold their textures as BC7 with an exact alpha, by the run's `encoder` (which outlives the painter; null: on the processor).
  void setTextureCompression(bool on, render::TextureEncoder* encoder) {
    textureCompression_ = on;
    textureEncoder_ = encoder;
  }
  // The times of the 3D scene the last `draw` recorded (a copy: the frame log's row of the picture reads them, `RecorderSink`); null when that picture drew no scene. `firstFence` is the scene's first list's fence.
  const render::RecordTimes* lastSceneTimes() const { return drewScene_ ? &lastScene_ : nullptr; }
  // The draws and the weight of the last scene's stream, for the tests and the study of what the menus' scenes weigh (0 before a scene is drawn).
  std::uint64_t lastSceneDraws() const { return lastDraws_; }
  std::uint64_t lastSceneWeight() const { return lastWeight_; }

  // The race loader's point (`0x217678` loads a race over the menus' data; ours: the first tick of the player's race's wait, `RaceLoadHooks`): every set the painter holds goes (the one in place, a parked one,
  // one on its way, one being built), its scene taken out of the recorder (`FrameRecorder::dropScene`) and freed on a thread of its own. The recorders stay (their targets and pipelines). The next picture whose
  // plan names cars builds a set again, and the menus' car gate answers Waiting until it is in place (as at the menus' first entry). Fails, with everything released all the same, when a wait for the GPU finds
  // the device lost.
  core::Status dropSets();

  // For the tests: how many set builds the painter has started, and whether it keeps a parked set (the garage demo's view, `Parked`).
  std::uint32_t buildsStarted() const { return buildsStarted_; }
  bool holdsParkedSet() const { return parked_.has_value(); }

 private:
  static constexpr std::int32_t kSlotWaiting = -1, kSlotUnavailable = -2;
  // What `carState` and `planState` read: per slot the installed set's model while it is drawable and wanted, `kSlotUnavailable` when it never will be, else `kSlotWaiting`; and whether the set covers `plan` (the
  // latest picture's: the list's cars and engines with the pages').
  void publishReady(const std::optional<MenuCarPlan>& plan);
  // The picture's layer from `layer`, checked against the output's width; and the scene of a posed picture (nothing when the tick poses none): `draw`'s two halves.
  core::Outcome<const render::menu::MenuLayerResult*> layerFor(const LayerSupply& layer, const rhi::Texture& output) const;
  std::optional<core::Outcome<std::uint64_t>> drawPosedScene(const MenuScenePicture& picture, const std::optional<MenuCarPlan>& plan, const LayerSupply& layer, rhi::Texture& output, std::uint32_t finalUse, bool newTick);

  // What the worker makes: the car set and, once the recorder exists, the scene staged for the GPU.
  struct Built {
    std::unique_ptr<MenuCarSet> set;
    std::unique_ptr<render::StagedScene> staged;
  };
  struct Building {
    MenuCarPlan plan;
    std::future<core::Outcome<Built>> result;
    bool park = false;   // K8 U5: the garage demo's turntable over a list's set: it goes to `pendingRecorder_` and the list's set is parked at its install (`menuParksSet`)
  };

  // A built set on its way to the GPU: its scene's copies are submitted in slices of `kSliceBytes`, one a picture, until all are (a slice moves less when the copy ring has no room: `render::StagedUpload`),
  // and the swap follows in the picture of the last. A parking set's slices go to `pendingRecorder_` while the list's recorder still draws.
  struct Ready {
    MenuCarPlan plan;
    Built built;
    bool park = false;
  };
  static constexpr std::uint64_t kSliceBytes = 8u << 20;   // at least 8 MB a slice (about 2 ms of GPU time), as the race's swap

  MenuScenePainter(rhi::Device& device, MenuData& data, render::MenuRecorder& twoD, const core::Clock& clock, unsigned threads, MenuSceneLook look, bool waitForSets, render::AntiAliasing aa);

  // A recorder over a scene of nothing, at this size; none (and the pictures stay 2D) when it cannot be made.
  std::unique_ptr<render::FrameRecorder> newRecorder(std::uint32_t width, std::uint32_t height);
  void startBuild(const MenuCarPlan& plan, std::uint32_t width, std::uint32_t height);
  // Takes the worker's result when it is done (or waits for it) as the set on its way (`ready_`). Fails only when a recorder it lets go cannot be released (`releaseRecorder`).
  core::Status finishBuild(bool wait);
  // One step of the way: a slice of the copies, or (all of them submitted, or `allAtOnce`) the swap that puts the set in place. Fails as `finishBuild` does.
  core::Status installReady(bool allAtOnce, std::uint32_t width, std::uint32_t height);

  // K8 U5: a list's set and its recorder, kept while the garage demo's turntable set is drawn (`menuParksSet`): the demo's return to its view loads nothing in the game, so the list's cars must be there at once
  // (a new build would leave the view empty for its build, about 25 ticks). What a tick's plan does to it is `menuParkedAction`; any set put in place without parking drops it.
  struct Parked {
    std::unique_ptr<MenuCarSet> set;
    std::unique_ptr<render::FrameRecorder> recorder;   // after `set`: it goes first (it may draw the set's own scene)
    std::uint64_t fence = 0;                           // a fence value past the recorder's last list (`device_.mark()` when it stopped drawing)
  };
  // Frees `recorder` (one the GPU is done with: `FrameRecorder::noteGpuDone` called) and the set a swap replaced on a thread of their own, the recorder first.
  void retire(std::unique_ptr<MenuCarSet> set, std::unique_ptr<render::FrameRecorder> recorder = nullptr);
  // Releases `recorder` (`retire`) once the GPU is past `fence` (no wait when it already is: a parked recorder stopped drawing long before); fails, with the recorder released all the same, when the wait finds
  // the device lost.
  core::Status releaseRecorder(std::unique_ptr<render::FrameRecorder> recorder, std::uint64_t fence);
  // Waits until the GPU is past `fence`, when it is not yet; a lost device is a failure (nothing is left to wait for).
  core::Status waitPast(std::uint64_t fence);
  core::Status dropParked();
  // What the tick's `plan` does to the parked set (`menuParkedAction`): kept, put back in place, or dropped.
  core::Status applyParked(const std::optional<MenuCarPlan>& plan);

  rhi::Device& device_;
  MenuData& data_;
  render::MenuRecorder& twoD_;
  const core::Clock& clock_;
  unsigned threads_;
  MenuSceneLook look_;
  bool waitForSets_;
  render::AntiAliasing aa_;   // the anti-aliasing the scene recorders resolve with (the player's choice, Taa in a deterministic picture)
  std::unique_ptr<MenuCarSet> set_;
  std::unique_ptr<render::FrameRecorder> recorder_;
  std::unique_ptr<view::ViewFacts> facts_;
  std::unique_ptr<view::ViewFacts> overFacts_;   // the first shot of the turntable's dissolve (O1)
  render::DissolveRecorder dissolve_;            // its picture's scratch target and the blend that lays it over
  render::MenuFloorFrame floor_;   // the tick's floor tiles (rebuilt each picture)
  std::optional<std::uint32_t> reportedVsCamera_;   // the VS page's car row a missing camera note was made for (D2009)
  std::uint32_t generation_ = 0;   // the set's: a new set is a cut of the whole picture
  MenuPlanMemory planMemory_;   // what the plan of a tick carries from the ticks before it (the last list, the engines and awards asked lately)
  std::optional<MenuCarPlan> failedPlan_;
  std::array<std::atomic<std::int32_t>, view::kMaxCars> readyModels_{};   // K8 G2: `publishReady`'s (`kSlotWaiting` from the constructor)
  std::atomic<std::uint8_t> planState_{static_cast<std::uint8_t>(State::Waiting)};   // playtest 2.3: `publishReady`'s
  std::optional<Ready> ready_;
  std::optional<Parked> parked_;   // K8 U5: the list's set while the garage demo's turntable set is drawn
  std::unique_ptr<render::FrameRecorder> pendingRecorder_;   // K8 U5: the recorder a parking set is staged into (made at its build's start), put in place at its install
  std::uint32_t buildsStarted_ = 0;
  unsigned sceneParts_ = 1;
  std::uint32_t minPartWeight_ = render::kMinWeightPerPart;
  bool textureFiltering_ = false;   // `setTextureFiltering`
  bool textureCompression_ = false;                 // `setTextureCompression`
  render::TextureEncoder* textureEncoder_ = nullptr;
  render::RecordTimes lastScene_;   // `lastSceneTimes`
  bool drewScene_ = false;
  std::uint64_t lastDraws_ = 0, lastWeight_ = 0;
  std::shared_ptr<render::FrameTargetPool> targets_;   // `shareTargets` (none: each recorder its own part)
  void adopt(render::FrameRecorder& recorder) const {
    recorder.setSceneParts(sceneParts_, minPartWeight_);
    if (targets_) recorder.shareTargets(targets_);
  }
  std::vector<std::future<void>> freeing_;   // the sets swaps replaced, being freed on threads of their own (an async future waits for its task when it goes)
  std::optional<Building> building_;   // last: the worker is joined before anything it reads goes
};

}  // namespace kamata::host::live
