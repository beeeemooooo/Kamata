#include "host/live/live_run.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/hash.h"
#include "core/profile.h"
#include "core/status.h"
#include "host/apply_settings.h"
#include "host/demo_stage.h"
#include "host/display_change.h"
#include "host/file_bytes.h"
#include "host/live/cinematic_pictures.h"
#include "host/live/cinematic_stage.h"
#include "host/live/menu_scene_painter.h"
#include "host/ray_tracing_load.h"
#include "host/live/recorder_scene_gpu.h"
#include "host/flow_lead.h"
#include "host/flow_music.h"
#include "host/focus_watch.h"
#include "host/frame_latency_choice.h"
#include "host/frame_log_sink.h"
#include "host/live/device_support.h"
#include "host/live/problem_dialog.h"
#include "host/live/launch_splash.h"
#include "host/live/precise_clock.h"
#include "host/live/recorder_sink.h"
#include "host/live/sound_device.h"
#include "host/live/window.h"
#include "host/live/wine_detect.h"
#include "host/menu_loader.h"
#include "host/menu_sound.h"
#include "host/pacing_choice.h"
#include "host/player_stage.h"
#include "host/prepared_race.h"
#include "host/race_command.h"
#include "host/race_loop.h"
#include "host/race_recordings.h"
#include "host/race_stage.h"
#include "host/run_races.h"
#include "host/size_follow.h"
#include "host/tick_observers.h"
#include "host/view_adapter.h"
#include "sim/race_mode_rules.h"
#include "render/frame/frame_recorder.h"
#include "render/frame/menu_recorder.h"
#include "render/present/frame_log_collector.h"
#include "render/present/swapchain_presenter.h"
#include "rhi/error.h"
#include "rhi/present/swapchain.h"

namespace kamata::host::live {

namespace {

double seconds(core::Nanoseconds ns) { return static_cast<double>(ns) / 1e9; }

// A picture timed on the display is paced by the display's flips; one timed on the program's clock must not also wait for a flip.
// What the options ask of the pacing, with what the swap chain said of tearing (false before it exists); `pacing_choice.h` decides what that means.
PacingRequest pacingRequestOf(const RaceOptions& options, bool tearingAvailable) { return {options.rate, options.vrr, options.fastForward, tearingAvailable, runningUnderWine()}; }

// The frame log's rows as the run produces them: the collector holds them until the GPU has finished their frames, the sink writes what it hands out.
class Log final : public FrameLogger {
 public:
  Log(rhi::Device& device, std::unique_ptr<FrameLogSink> sink) : device_(device), sink_(std::move(sink)) {
    if (sink_ != nullptr) sampleVram();   // the first query makes the DXGI factory and adapter: done at the start, not inside the first frame
  }

  void submitted(const render::FrameLogRecord& row, std::uint64_t fence) override {
    render::FrameLogRecord logged = row;
    if (sink_ != nullptr) logged.vramMiB = sampleVram();   // no frame log asked, no query
    collector_.submitted(logged, fence);
    drain(false);
  }

  // The end of a run, after the device is idle: every row goes out and the file is closed. Returns a message when a row or the file could not be written.
  std::string finish() {
    drain(true);
    if (sink_ == nullptr) return error_;
    const core::Status closed = sink_->close();
    if (!closed.ok() && error_.empty()) error_ = closed.error;
    return error_;
  }

 private:
  // The video memory in use (local segment, MiB), asked of the device once in kVramEvery frames and carried between (the frame log's version 2 column; 0 when the device cannot tell).
  std::uint32_t sampleVram() {
    constexpr unsigned kVramEvery = 60;
    if (framesSinceVram_++ % kVramEvery == 0) {
      const rhi::MemoryInfo info = device_.memoryInfo();
      vramMiB_ = info.valid ? static_cast<std::uint32_t>(std::min<std::uint64_t>(info.localUsage >> 20, 0xFFFFFFFFu)) : 0;
    }
    return vramMiB_;
  }

  void drain(bool all) {
    scopes_.clear();
    device_.takeScopeTimes(scopes_);
    for (const rhi::ScopeTime& time : scopes_) collector_.gpuTime(time);
    const std::vector<render::FrameLogRecord> rows = all ? collector_.takeAll() : collector_.takeFinished();
    if (sink_ == nullptr) return;
    for (const render::FrameLogRecord& row : rows) {
      const core::Status written = sink_->append(row);
      if (!written.ok() && error_.empty()) error_ = written.error;
    }
  }

  rhi::Device& device_;
  std::unique_ptr<FrameLogSink> sink_;
  render::FrameLogCollector collector_;
  std::vector<rhi::ScopeTime> scopes_;
  unsigned framesSinceVram_ = 0;
  std::uint32_t vramMiB_ = 0;
  std::string error_;
};

// How long a minimised window (no pixels to draw) waits between looks at the events.
constexpr core::Nanoseconds kMinimisedWait = 20'000'000;

// The window as the loop's host: its events and controls, and the swap chain and the recorders' sized parts made again for the window's size when it changes (each waits for the GPU
// first). `resizeAt` is the check of the resize (`--resize-at`): the window is made another size once, after that many pictures.
class WindowHost final : public LoopHost, public RumbleSink {
 public:
  // `watchFocus`: the window is shown and played by hand, so a window with no input focus suspends the run (a hidden window never has focus and is never suspended). `sound`, when given, is paused with it.
  // `presenter` and `request` are the run's pacing: a change of the display under the window re-picks it (`presenterSetupFor`, `displayLatency` the options') and re-arms the presenter (`display_change.h`).
  WindowHost(Window& window, rhi::Swapchain& chain, std::vector<render::FrameRecorder*> recorders, core::WaitingClock& clock, std::optional<ResizeAt> resizeAt, bool watchFocus, SoundDevice* sound,
             render::SwapchainPresenter& presenter, const PacingRequest& request, std::uint32_t displayLatency, std::function<void(std::uint64_t)> perPicture)
      : window_(window), chain_(chain), recorders_(std::move(recorders)), clock_(clock), resize_(resizeAt), watchFocus_(watchFocus), sound_(sound), presenter_(presenter), request_(request),
        displayLatency_(displayLatency), perPicture_(std::move(perPicture)) {}

  bool pump(std::uint64_t pictures, bool escapeQuits) override {
    if (!window_.pump(escapeQuits)) return false;
    if (const auto resize = resize_.due(pictures)) window_.resize(resize->width, resize->height);
    if (perPicture_) perPicture_(pictures);
    for (const DisplayEvent event : window_.takeDisplayEvents()) display_.note(event, pictures);
    pictures_ = pictures;
    return true;
  }

  // A device failure while resizing throws `rhi::Error`, which `runLive` reports and which ends the run; the outcome is for what is checked here.
  core::Outcome<SizeFollow> follow() override {
    using Result = core::Outcome<SizeFollow>;
    const SizeFollow decision = decideSizeFollow(window_.width(), window_.height(), recorders_.front()->width(), recorders_.front()->height());
    if (decision.kind == SizeKind::Resized) {
      KAMATA_ZONE("resize");
      chain_.resize(decision.width, decision.height);
      if (const core::Status followed = checkChainFollowed(chain_.width(), chain_.height(), decision.width, decision.height); !followed.ok()) return Result::failure(followed.error);
      for (render::FrameRecorder* recorder : recorders_) recorder->resize(decision.width, decision.height);
    }
    if (decision.kind != SizeKind::Minimised) {   // after the size: a change of scale moves the pixels first, and the compositor's timing is read for the window as it is now
      if (const core::Status rearmed = rearmForDisplay(); !rearmed.ok()) return Result::failure(rearmed.error);
    }
    return Result::success(decision);
  }

  // A change of the display under the window that has settled (`settleDisplayChange`): the compositor's timing is read again and the presenter re-armed with the pacing chosen from it. Events that arrive while the window
  // is minimised or the run suspended wait: the settling counts pictures, and none are made then.
  core::Status rearmForDisplay() {
    if (!display_.pending()) return core::done();
    const rhi::DisplayTiming timing = chain_.displayTiming();
    PacingRequest request = request_;
    request.tearingAvailable = chain_.tearingAvailable();
    const DisplayRearm change = settleDisplayChange(display_, pictures_, request, {timing.valid, timing.refreshPeriodNs}, displayLatency_);
    if (change.kind == DisplayRearm::Kind::None) return core::done();
    std::printf("%s\n", change.report.c_str());
    if (change.kind == DisplayRearm::Kind::Apply) {
      try {
        presenter_.rearm(change.setup.config);
      } catch (const std::invalid_argument& refused) {   // (`presenterSetupFor` gives a pacing with a period: a defect, not a device failure)
        return core::failed(std::string("the presenter refused the new display's pacing: ") + refused.what());
      }
    }
    return core::done();
  }

  void idle() override { clock_.sleepUntil(clock_.now() + kMinimisedWait); }
  bool suspended() override {
    const bool suspended = suspendedForFocus(watchFocus_, window_.hasFocus(), everFocused_);
    if (suspended != suspended_) {   // the controller goes quiet (the window's focus handling, `Window::rumble`) and the device stops while the run waits, and starts again with it
      suspended_ = suspended;
      if (sound_ != nullptr) sound_->pause(suspended);
    }
    return suspended;
  }
  ControlState controls() override { return window_.controls(); }
  void set(const RumbleLevels& levels) override { window_.rumble(levels); }

 private:
  Window& window_;
  rhi::Swapchain& chain_;
  std::vector<render::FrameRecorder*> recorders_;   // one for each scene on the GPU: all are the window's size
  core::WaitingClock& clock_;
  ScheduledResize resize_;
  bool watchFocus_;
  SoundDevice* sound_;
  bool suspended_ = false;
  render::SwapchainPresenter& presenter_;
  PacingRequest request_;
  std::uint32_t displayLatency_;
  std::function<void(std::uint64_t)> perPicture_;   // called with the picture count at every pump (empty: nothing): the developer's `--remove-device-at`, made by the run
  DisplayChangeWatch display_;
  std::uint64_t pictures_ = 0;   // the picture the last `pump` was for
  bool everFocused_ = false;   // the window has had the input focus once (`suspendedForFocus`)
};

// The mode in front at the end of a flow run, by name.
const char* modeName(flow::Mode mode) {
  switch (mode) {
    case flow::Mode::Logo: return "the logo";
    case flow::Mode::Title: return "the title";
    case flow::Mode::Loading: return "the loading wait";
    case flow::Mode::Demo: return "the demo";
    case flow::Mode::Cinematic: return "the cinematic";
    case flow::Mode::Results: return "the results";
    case flow::Mode::Race: return "the race";
    case flow::Mode::Replay: return "the replay";
    case flow::Mode::Menus: return "the menus";
    case flow::Mode::Ending: return "the ending";
  }
  return "?";
}

// `raceTicks` and `replayHash` are what the run's race ran: the loop's own ticks and chain, or (a flow run, whose races are the player stage's) the last race's.
void printSummary(const LoopTotals& t, std::uint64_t raceTicks, std::uint64_t replayHash, const render::SwapchainPresenter& presenter, rhi::Device& device) {
  const double perPicture = t.pictures == 0 ? 0.0 : seconds(t.cpuNs) * 1e3 / static_cast<double>(t.pictures);
  std::printf("windowed run: %llu pictures drawn (%llu with no camera), %llu ticks, %llu pictures dropped, %llu resizes; replay hash %s\n", static_cast<unsigned long long>(t.pictures),
              static_cast<unsigned long long>(t.blank), static_cast<unsigned long long>(raceTicks), static_cast<unsigned long long>(t.dropped), static_cast<unsigned long long>(t.resizes),
              core::toHex16(replayHash).c_str());
  std::printf("presenter: %llu latency waits timed out, %llu presents occluded, %llu pictures timed on the program's own clock; CPU %.3f ms a picture\n",
              static_cast<unsigned long long>(presenter.latencyTimeouts()), static_cast<unsigned long long>(presenter.occludedPresents()),
              static_cast<unsigned long long>(presenter.syntheticPictures()), perPicture);
  if (presenter.rejectedPeriod() != 0) {
    std::printf("presenter: the compositor's period of %lld ns was not believed (the pictures were shown every %lld ns)\n", static_cast<long long>(presenter.rejectedPeriod()),
                static_cast<long long>(presenter.measuredPeriod()));
  }
  const rhi::RetireStats retire = device.retireStats();
  std::printf("retire queue: %llu waiting, %llu parked, %llu parked released (%llu in waits, %llu forced)\n", static_cast<unsigned long long>(retire.waiting),
              static_cast<unsigned long long>(retire.parked), static_cast<unsigned long long>(retire.parkedReleased), static_cast<unsigned long long>(retire.parkedInWaits),
              static_cast<unsigned long long>(retire.parkedFallbacks));
}

// Where the run's races are recorded: where `--record` says (an explicit file, which must be writable before the run starts) and, in a run played by hand, the "last race" file of the user's data folder (a courtesy: a failure to
// find or write it is a warning, never an error exit). A flow run records each race it runs (`race_recordings.h`); `--race` records its one race to the explicit file, else to the last-race file.
core::Outcome<RaceRecordings> planRecordings(const RaceOptions& options) {
  RaceRecordings files;
  if (const core::Status refused = checkDebugOptions(options); !refused.ok()) return core::Outcome<RaceRecordings>::failure(refused.error);   // (the entry point refused it already)
  files.explicitPath = options.record;
  if (!options.record.empty()) {
    if (const core::Status writable = checkWritable(options.record); !writable.ok()) return core::Outcome<RaceRecordings>::failure("--record: " + writable.error);
  }
  if (options.debugCameraCycle) {   // no recording of any kind: a race with the camera cycle would not reproduce without it (`checkDebugOptions` refused --record already)
    if (options.playedByHand()) std::printf("debug camera cycle: the race is not recorded (not even to the last-race file)\n");
    return core::Outcome<RaceRecordings>::success(std::move(files));
  }
  if (options.playedByHand() && (options.flow || options.record.empty())) {
    files.lastRace = options.lastRaceFile;
    if (files.lastRace.empty()) std::fprintf(stderr, "warning: no folder for the player's files: the race is not recorded\n");
  }
  return core::Outcome<RaceRecordings>::success(std::move(files));
}

// Says what the recordings did, and returns the explicit file's error, else empty (a failure of it is an error exit). `ticks` is the one race's tick count (`--race`), or 0 for a run of several races.
std::string reportRecordings(const RecordingReport& report, std::uint64_t ticks) {
  for (const std::string& path : report.written) {
    if (ticks > 0) std::printf("recorded %llu ticks to %s\n", static_cast<unsigned long long>(ticks), path.c_str());
    else std::printf("recorded a race to %s\n", path.c_str());
  }
  for (const std::string& warning : report.warnings) std::fprintf(stderr, "warning: %s\n", warning.c_str());
  return report.error.empty() ? std::string() : "the recording: " + report.error;
}

// The controller's motors, which the race stage is made with before the window's host exists: it forwards to the host once there is one.
class RumbleRelay final : public RumbleSink {
 public:
  void follow(RumbleSink* target) { target_ = target; }
  void set(const RumbleLevels& levels) override {
    if (target_ != nullptr) target_->set(levels);
  }

 private:
  RumbleSink* target_ = nullptr;
};

// The run's sound output: the ring every race's sound and the screens' music write to, and the device that reads it. The ring is declared first and so goes last: the device is released before it, and the flow's music
// (owned by the flow's run, which is declared before this) only borrows the ring and writes nothing when it goes.
struct SoundOutput {
  std::optional<AudioRing> ring;
  std::unique_ptr<SoundDevice> device;
  FlowMusic* music = nullptr;   // the screens' music, played into the same ring while the screens run, when the device is there (D886)
  MenuSound* menuSound = nullptr;   // the game's menus' sound (K8 A1), lent the ring; it stops writing before the ring is released (`~SoundOutput`)
  ~SoundOutput() {
    if (menuSound != nullptr) menuSound->dropOutput();   // the sound outlives this object (the menus' setup owns it): it must not keep a pointer into a ring that is gone
  }
};

// Opens the device in a run that is heard: not hidden, no hash expected (the same rule as the hand-played controls) and not `--no-sound`. The sound itself is made in every run (the simulation reads its report).
void openSound(SoundOutput& out, const RaceOptions& options, bool raceHasSound, FlowRun* flowRun, MenuSound* menuSound) {
  if (!raceHasSound || !options.sound || !options.playedByHand() || options.fastForward) return;   // fast-forward is silent: a ring no device drains would block the run
  out.ring.emplace(kRingFrames, kRingPrimeFrames);
  auto opened = SoundDevice::open(*out.ring);
  if (!opened.ok()) {
    out.ring.reset();
    std::printf("sound: no audio device, the race runs silent (%s)\n", opened.error.c_str());   // a machine with no sound card still plays
    return;
  }
  out.device = std::move(opened.value);
  if (flowRun != nullptr && flowRun->music) {
    out.music = flowRun->music.get();
    out.music->borrowOutput(*out.ring);
  }
  if (menuSound != nullptr) {   // the menus' sound writes the same ring from the menus' ticks (K8 A1); the race's sound writes it from its own, and never in the same tick
    out.menuSound = menuSound;
    menuSound->borrowOutput(*out.ring);
  }
}

// The windowed run, made in phases that are each a step of the set-up (the window, the races, the device, the screens, the presentation, the stages and the flow) and then played. **The members are declared in the order they are
// made and so are released in reverse**: the races (`races_`) are declared last and go first, joining any load in flight (the player stage's `RaceSwap` uses the scene GPU, the device and the clock) and freeing the race while the
// sound's ring (`sound_`), the recorders and the device are alive, on every way out of the run; then the stages and the flow, the presentation, the GPU idle (`flush_`) before the recorders, the chain and the device are released,
// and the window last. `races_` is made early (the device wants the first race's scene) and only its place here is late.
class LiveRun {
 public:
  explicit LiveRun(const RaceOptions& options) : options_(options), sized_(options) {}
  ~LiveRun() {
    if (menuLoader_) menuLoader_->stop();   // first: the menus' worker stops building while the rest is released (a run left during the menus' entry does not wait for it)
  }

  int run() {
    if (options_.playedByHand()) splash_ = LaunchSplash::open();   // something on the screen while the races, the demo and the device load (closed when the window is shown)
    const core::Nanoseconds begin = clock_.now();
    if (const core::Status prepared = prepare(); !prepared.ok()) {
      splash_.reset();   // not behind the error's dialog
      return reportError(prepared.error);
    }
    std::printf("set-up: %.3f s before the first picture\n", seconds(clock_.now() - begin));   // the boot's wait (docs/status/k8/memory.md section 9)
    std::fflush(stdout);   // (a run that is stopped from outside still has the line)
    return play();
  }

 private:
  // The launch window's bar over the set-up, by the steps' times on the owner's PC: the screens' data about 1 s, the device 1.3 s, the rest some tenths (the cinematic's city loads behind the logo now, not in the set-up).
  static constexpr float kRacesFrom = 0.01f, kRacesTo = 0.40f, kAfterDevice = 0.97f, kAfterScreens = 0.99f;
  LoadProgress launchProgress(float from, float to) {
    if (!splash_) return {};
    return progressPart([splash = splash_.get()](float done) { splash->setProgress(done); }, from, to);
  }
  void reachLaunch(float done) {
    if (splash_) splash_->setProgress(done);
  }

  core::Status prepare() {
    core::Status step = openWindow();
    if (step.ok()) step = startMenus();
    if (step.ok()) reachLaunch(kRacesFrom);
    if (step.ok()) step = loadRaces();
    if (step.ok()) step = openDevice();
    if (step.ok()) reachLaunch(kAfterDevice);
    if (step.ok()) step = openScreens();
    if (step.ok()) reachLaunch(kAfterScreens);
    if (step.ok()) step = openPresentation();
    if (step.ok()) step = makeStages();
    return step;
  }

  core::Status openWindow() {
    const auto recordings = planRecordings(options_);
    if (!recordings.ok()) return core::failed(recordings.error);
    recordings_ = recordings.value;
    if (!clock_.highResolution()) std::printf("clock: this system has no high-resolution timer, so the waits are coarse (up to 15 ms late)\n");
    auto window = Window::create("Kamata", options_.width, options_.height, options_.fullScreen);
    if (!window.ok()) return core::failed(window.error);
    window_ = std::move(window.value);
    window_->setPadLayout(options_.padLayout);
    if (options_.rayShadows || options_.rayReflections || options_.antiAliasing != render::AntiAliasing::Taa) {
      std::printf("graphics: ray_shadows %s, ray_reflections %s, anti_aliasing %s\n", options_.rayShadows ? "on" : "off", options_.rayReflections ? "on" : "off", antiAliasingName(options_.antiAliasing));
    }
    if (window_->nativeHandle() == nullptr) return core::failed("the window has no native handle to make a swap chain on");
    sized_.width = window_->width();   // the picture is the window's size in pixels
    sized_.height = window_->height();
    if (options_.flow) sizeBackgroundLoads();   // the opening cinematic leads to the title in a menus run too (K8: the owner's play-through starts with the logo, the cinematic and the attract demo)
    return core::done();
  }

  // The game's menus (K8 H0; the flow's own since fast boot C): their sound now, so that the logo and the title are heard, and their pictures, tables and career on a worker (`MenuLoader`), which the menus'
  // entry starts with its first tick (owner 2026-11-24: load when the original game does it) and asks for when it needs them; their GPU parts are made then (`makeMenuGpuParts`).
  core::Status startMenus() {
    if (!options_.flow) return core::done();
    const core::Nanoseconds begin = clock_.now();
    auto sound = makeMenuSound(discPath(options_));
    if (!sound.ok()) return core::failed(sound.error);
    screenSound_ = std::move(sound.value);
    std::printf("menus' sound: the banks and the music from the disc in %.3f s\n", seconds(clock_.now() - begin));
    menuLoader_ = std::make_unique<MenuLoader>(options_, discPath(options_), options_.careerFile, screenSound_.get(), [this](MenuSetup& setup) { return makeMenuGpuParts(setup); });
    return core::done();
  }

  // The menus' GPU parts, when they arrive (on the tick's thread, at the window's size of that tick): the recorder of their pictures, drawn by the screens' HUD pass, and the painter of their 3D scenes under their
  // 2D (K8 R1). In a run played by hand the painter builds its car sets in the background and is the garage's car gate (K8 G2: the car view waits for its set behind NOW LOADING, D1869). Any other run has no
  // gate and its pictures wait for their sets, as the deterministic `--menus --shot` does: its ticks never wait on a build, so they do not depend on how fast the PC builds them (D1959).
  core::Outcome<const MenuCarGate*> makeMenuGpuParts(MenuSetup& setup) {
    using Result = core::Outcome<const MenuCarGate*>;
    std::printf("menus: %zu sprites, %zu fonts and the tables from the disc in %.3f s (the worker's own load, started at the menus' entry; the entry waited %.3f s for it); the career is %s\n",
                setup.data->art.sprites.size(), setup.data->art.fonts.size(), menuLoader_->loadSeconds(), menuLoader_->entryWaitSeconds(), setup.loaded.c_str());
    if (screens_ == nullptr) return Result::success(nullptr);
    menuArtRecorder_.emplace(*device_, setup.data->art.sheets, 1);
    screens_->useMenuArt(*menuArtRecorder_, setup.data->band.get(), setup.data->endingPictures.get());
    const bool byHand = options_.playedByHand();
    auto painter = MenuScenePainter::make(*device_, *setup.data, *menuArtRecorder_, clock_, std::max(1u, options_.threads / 2), chosenAntiAliasing(), /*waitForSets=*/!byHand, chain_->width(), chain_->height());
    if (!painter.ok()) return Result::failure(painter.error);
    menuPainter_ = std::move(painter.value);
    menuPainter_->setSceneParts(options_.sceneParts.value_or(render::kDefaultSceneParts), options_.sceneMinWeight);   // the menus' 3D scenes in parts as the race's (K10 deck pacing)
    screens_->useMenuScenes(*menuPainter_);
    return Result::success(byHand ? menuPainter_.get() : nullptr);
  }

  // The anti-aliasing the player chose (Taa in every run not played by hand, `carryGraphicsChoices`).
  render::AntiAliasing chosenAntiAliasing() const {
    return carriedAntiAliasing(options_);
  }

  // What the loads behind the screens are made for: the cinematic's city and the demos load on half the threads (`sized_`, the demo stage's options; the cinematic stage's loader), so that the logo's fade, the cinematic's
  // opening and the waits' animations keep a core to draw on (owner 2026-11-24, the Deck's lag).
  void sizeBackgroundLoads() {
    sized_.threads = std::max(1u, options_.threads / 2);
    cinematicSettings_.renderWidth = sized_.width;
    cinematicSettings_.renderHeight = sized_.height;
    cinematicSettings_.temporal = options_.temporal;
    carryGraphicsChoices(options_, cinematicSettings_);
  }

  // The race prepared at the start (the loop's own), or the flow's screens' data and demo race: a flow loads no player's race here (docs/status/k8/memory.md P2: the game loads none at boot; its menus'
  // choice is loaded behind the wait, the default race too).
  core::Status loadRaces() {
    std::unique_ptr<RaceStage> first;
    if (options_.flow) {
      auto made = prepareFlowRun(sized_, discPath(options_), clock_, launchProgress(kRacesFrom, kRacesTo));
      if (!made.ok()) return core::failed(made.error);
      flowRun_.emplace(std::move(made.value));
      std::printf("flow: the screens' data and the default race's HUD art in %.3f s (no race, no demo and no menus' data at the start: each loads behind its own wait, as the game's does)\n", seconds(flowRun_->screensTime));
    } else {
      auto made = prepareRace(sized_, discPath(options_), clock_, launchProgress(kRacesFrom, kRacesTo));
      if (!made.ok()) return core::failed(made.error);
      std::printf("%s\n", describeLoad(made.value, options_.threads).c_str());
      first = std::make_unique<RaceStage>(std::move(made.value), rumbleSink(), recordings_.any(), options_.devWinKey);
    }
    races_.emplace(std::move(first), recordings_);
    return core::done();
  }

  // The device, the swap chain and the recorders of the race's scene and the demo's.
  core::Status openDevice() {
    const core::Nanoseconds deviceBegin = clock_.now();
    auto device = makeDevice(options_);
    if (!device.ok()) return core::failed(device.error);
    device_ = std::move(device.value);
    rhi::SwapchainDesc desc;
    desc.nativeWindow = window_->nativeHandle();
    desc.width = sized_.width;
    desc.height = sized_.height;
    const FrameLatencyChoice latency = frameLatencyFor(options_.frameLatency, runningUnderWine());   // 2 under Wine or Proton, 1 on Windows, unless kamata.ini or --frame-latency says
    desc.maxLatency = latency.pictures;
    std::printf("%s\n", latency.description.c_str());
    desc.allowTearing = wantsTearing(pacingRequestOf(options_, false));
    chain_ = rhi::Swapchain::create(*device_, desc);
    if (chain_->width() != sized_.width || chain_->height() != sized_.height) {
      return core::failed("the swap chain is " + std::to_string(chain_->width()) + "x" + std::to_string(chain_->height()) + " and the frames are built for " + std::to_string(sized_.width) + "x" +
                          std::to_string(sized_.height));
    }
    if (const std::string refused = tearingRefusal(pacingRequestOf(options_, chain_->tearingAvailable())); !refused.empty()) return core::failed(refused);
    render::setAntiAliasingFallbackSink([](const std::string& note) { std::printf("anti-aliasing: a recorder fell back to the own TAA during the run (%s)\n", note.c_str()); std::fflush(stdout); });
    if (flowRun_) {   // no race yet: a scene of nothing until the first race's is put in place, and the default race's HUD sheets (a first race whose differ swaps them in, playtest 2 A)
      recorder_.emplace(*device_, render::sceneOfNothing(), flowRun_->hudArt.sheets, chain_->width(), chain_->height(), clock_, chosenAntiAliasing());
      recorder_->setSceneParts(options_.sceneParts.value_or(render::kDefaultSceneParts), options_.sceneMinWeight);   // the race's recorder (K10 deck pacing); the menus' and the cinematic's recorders draw in parts too
    } else {
      FrameBuilder& frames = races_->inPlace()->frames();
      const auto decided = chooseRayTracingFor(frames, device_->caps().rayQuery, options_.refusesRayTracingDowngrade());   // K9: decided before the scene is uploaded (the reflections' mip levels are made by the decision and must be in the upload)
      if (!decided.ok()) return core::failed(decided.error);
      const render::RtOptions rayTracing = decided.value;
      recorder_.emplace(*device_, frames.scene(), frames.hudArt().sheets, chain_->width(), chain_->height(), clock_, chosenAntiAliasing());
      if (rayTracing.enabled) recorder_->enableRayTracing(frames.scene(), rayTracing, frames.rayTracingTable());   // K9: only with --ray-shadows or --ray-reflections
      recorder_->setSceneParts(options_.sceneParts.value_or(render::kDefaultSceneParts), options_.sceneMinWeight);
      std::array<render::PictureRect, view::kMaxViews> views{};   // a split race's pictures and the vendor contexts' warm-up, before the first picture (the flow's races get the same from `RaceSwap::finish`)
      const std::size_t viewCount = splitViewRects(sim::raceModeOf(races_->inPlace()->session().state().race), chain_->width(), chain_->height(), views);
      recorder_->prepareViews(std::span<const render::PictureRect>(views.data(), viewCount));   // (none for one view: only the vendor context of the whole picture is made now)
      checkReflectionMipsUploaded(*recorder_, frames, rayTracing);
      frames.releaseTexels();   // the recorder has uploaded them (docs/status/k8/memory.md)
    }
    if (flowRun_) {   // the demos' recorder: a scene of nothing until the first demo's is put in place (P3); no demo draws the HUD (mode 8), its sheets are the default race's
      demoRecorder_ = std::make_unique<render::FrameRecorder>(*device_, render::sceneOfNothing(), flowRun_->hudArt.sheets, chain_->width(), chain_->height(), clock_, chosenAntiAliasing());
      demoRecorder_->setSceneParts(options_.sceneParts.value_or(render::kDefaultSceneParts), options_.sceneMinWeight);   // the demos' scene in parts as the race's (K10 demo race: it drew in one list)
    }
    std::printf("device: %s, %ux%u, %zu pipelines; device, swap chain and scene on the GPU %.3f s\n", device_->adapterName().c_str(), chain_->width(), chain_->height(), recorder_->pipelineCount(),
                seconds(clock_.now() - deviceBegin));
    std::printf("%s\n", stencilReferenceReport(device_->caps().shaderStencilRef, recorder_->stencilFromShader()).c_str());
    if (const render::AntiAliasing want = chosenAntiAliasing(); want != render::AntiAliasing::Taa) {   // said once, at window open: what the player asked for and what the picture is made with
      if (recorder_->antiAliasing() == want) std::printf("anti-aliasing: %s\n", antiAliasingName(want));
      else std::printf("anti-aliasing: %s was asked for and is not available (%s): the own TAA is used\n", antiAliasingName(want), recorder_->antiAliasingNote().c_str());
    }
    return core::done();
  }

  // The pictures of the screens before the race, the guard that idles the GPU before any of it is released, and the opening cinematic's scene.
  core::Status openScreens() {
    if (flowRun_) {
      auto made = ScreenPictures::make(*device_, flowRun_->screens);
      if (!made.ok()) return core::failed(made.error);
      screens_ = std::move(made.value);
    }
    flush_.emplace(*device_, options_.debugReport);   // after the recorders: the GPU is idle before they and the chain are released, on every way out
    if (flowRun_) {   // after the guard: released with the GPU idle
      // The cinematic's plan and its first city's load, which runs during the logo and is put in place at its end (`LogoFlowScreen`: the game's background load runs there; docs/status/k8/memory.md 8.9).
      auto made = startCinematic(*device_, discPath(options_), flowRun_->hudArt.sheets, cinematicSettings_, sized_.threads, chain_->width(), chain_->height(), clock_, options_.playedByHand(), options_.characterSkin, chosenAntiAliasing());
      if (!made.ok()) return core::failed(made.error);
      cinematic_.emplace(std::move(made.value));
      cinematic_->pictures->setSceneParts(options_.sceneParts.value_or(render::kDefaultSceneParts), options_.sceneMinWeight);   // the cinematic's scene in parts as the race's and the menus' (K10 cinematic parts)
      screens_->useCinematic(cinematic_->pictures.get());
    }
    return core::done();
  }

  // The pacing and the presenter, the sound output, the window shown, the frame log, the sink the loop draws through and the window as the loop's host.
  core::Status openPresentation() {
    const rhi::DisplayTiming timing = chain_->displayTiming();
    const PacingRequest request = pacingRequestOf(options_, chain_->tearingAvailable());
    const auto setup = presenterSetupFor(request, {timing.valid, timing.refreshPeriodNs}, options_.displayLatency);
    if (!setup.ok()) return core::failed(setup.error);
    const PacingChoice& choice = setup.value.choice;
    std::printf("pacing: %s, %s, a period of %lld ns\n", choice.description.c_str(), describePictures(choice.pacing).c_str(), static_cast<long long>(choice.pacing.framePeriod));
    const render::SwapchainPresenterConfig& config = setup.value.config;
    presenter_.emplace(*chain_, clock_, config);
    openSound(sound_, options_, flowRun_ || races_->inPlace()->sound() != nullptr, flowRun_ ? &*flowRun_ : nullptr, screenSound_.get());   // (every race of a flow has its sound)
    if (!options_.hidden) window_->show();
    splash_.reset();   // after the window is shown, so that the focus passes from one to the other
    std::unique_ptr<FrameLogSink> frameLog;
    if (!options_.frameLog.empty()) {
      auto opened = FrameLogSink::open(options_.frameLog);
      if (!opened.ok()) return core::failed(opened.error);
      frameLog = std::move(opened.value);
    }
    log_.emplace(*device_, std::move(frameLog));
    pictures_.emplace(*recorder_, *presenter_, rhi::UsePresent, screens_.get(), demoRecorder_.get());
    std::vector<render::FrameRecorder*> recorders{&*recorder_};
    if (demoRecorder_) recorders.push_back(demoRecorder_.get());
    if (cinematic_) recorders.push_back(&cinematic_->pictures->recorder());
    std::function<void(std::uint64_t)> perPicture;
    if (options_.removeDeviceAt) {   // `--remove-device-at`: the device is lost for real, once; the next call that reaches it fails as a lost device
      perPicture = [device = device_.get(), at = *options_.removeDeviceAt, done = false](std::uint64_t pictures) mutable {
        if (done || pictures < at) return;
        done = true;
        device->removeDevice();
      };
    }
    host_.emplace(*window_, *chain_, std::move(recorders), clock_, options_.resizeAt, options_.watchFocus(), sound_.device.get(), *presenter_, request, options_.displayLatency, std::move(perPicture));
    rumble_.follow(&*host_);
    return core::done();
  }

  // The demos one after the other (D813): the stage owns the demo in place and loads the next, its scene is put in the demo recorder's place at the wait's end; the player's races (ours, D1045) or the loop's own race; the
  // limit of the loop; and the flow's screens over them.
  core::Status makeStages() {
    AudioRing* const ring = sound_.ring ? &*sound_.ring : nullptr;
    if (flowRun_) {
      demoGpu_.emplace(*device_, *demoRecorder_);
      stage_.emplace(flowRun_->firstPlan, *flowRun_->planner, sized_, discPath(options_), ring, clock_, *demoGpu_, options_.playedByHand());   // played by hand: a late load holds the wait
    }
    if (!flowRun_) {
      races_->stepOwn(ring);
      return core::done();
    }
    const std::uint32_t libraryRandom = flowRun_->libraryRandom;
    // The menus' choice and the pause menu's retire load a race on another thread, and its scene is put in the race recorder's place at the wait's end.
    playerGpu_.emplace(*device_, *recorder_, &flowRun_->hudArt);   // the HUD art the recorder was made with (`openDevice`): a race with other sheets swaps them in (playtest 2 A)
    RaceOptions loadOptions = sized_;
    loadOptions.threads = options_.threads;   // the cinematic's load is long done by the time a race is asked for: the races take every thread
    PlayerRaces& races = races_->handToPlayers(loadOptions, discPath(options_), options_.vibration(), rumbleSink(), ring, clock_, *playerGpu_, options_.playedByHand());   // played by hand: a late load holds the wait
    const FlowParts parts{.logoData = flowRun_->screens.logo,
                          .titleWords = flowRun_->screens.title.words,
                          .libraryRandom = libraryRandom,
                          .startAtTick = options_.browse && !options_.pressStartAt ? std::optional<std::uint64_t>(0) : options_.pressStartAt,   // the browser has no one at the title: Start is pressed from the first tick
                          .loadingWords = &flowRun_->screens.loading.words,
                          .demoSource = &*stage_,
                          .cinematicPlan = cinematic_ ? &cinematic_->plan : nullptr,
                          .cinematicStream = sound_.music != nullptr ? flowRun_->cinematicMusic.get() : nullptr,
                          .cinematicSource = cinematic_ ? cinematic_->stage.get() : nullptr,
                          .races = &races,
                          .music = &races_->musicWord(),
                          .script = options_.script,
                          .menuArrival = menuLoader_.get(),   // the menus' entry asks for them (fast boot C)
                          .holdLateMenus = options_.playedByHand(),   // played by hand: late menus hold the entry; otherwise it waits for them, so the ticks never depend on the load
                          .screenSound = screenSound_.get(),
                          .problems = &problems_};
    auto lead = FlowLead::make(parts);
    if (!lead.ok()) return core::failed(lead.error);
    lead_ = std::move(lead.value);
    return core::done();
  }

  // A race alone ends at its source's ticks; a flow run has no end of its own (its races are the player's: one ends in a finish, another is left) and stops after `--ticks` race ticks, all its races together, or when the window is closed.
  std::uint64_t limit() { return options_.flow ? options_.maxTicks : std::min(races_->inPlace()->source().ticks(), options_.maxTicks); }

  int play() {
    const RaceLoop loop{.race = races_->loopRace(),
                        .pacer = *presenter_,
                        .sink = *pictures_,
                        .host = *host_,
                        .log = *log_,
                        .clock = clock_,
                        .limit = limit(),
                        .playedByHand = options_.playedByHand(),
                        .lead = lead_ ? &lead_->lead : nullptr,
                        .flowMusic = sound_.music};
    auto totals = runRaceLoop(loop);
    device_->flush();   // the GPU is done: the last frames' times are in
    const std::string logProblem = log_->finish();
    return finish(totals, logProblem);
  }

  // The end of a run: the races are closed (the controller stops vibrating) and recorded, what the run did is said, and the exit code is made. A failure of the loop, of the explicit recording or of the frame log is an error.
  int finish(const core::Outcome<LoopTotals>& totals, const std::string& logProblem) {
    const RacesEnd ended = races_->finish();
    if (!totals.ok()) return reportError(totals.error);
    if (const std::string problem = reportRecordings(ended.recorded, lead_ ? 0 : ended.ticks); !problem.empty()) return reportError(problem);
    if (sound_.music != nullptr) std::printf("%s\n", sound_.music->summary().c_str());
    if (lead_) {
      std::printf("the player's race in place: %llu ticks, replay hash %s; %u races recorded; the flow ended in %s\n", static_cast<unsigned long long>(ended.ticks), core::toHex16(ended.replayHash).c_str(),
                  ended.recordedRaces, modeName(lead_->lead.mode()));
    }
    if (RaceStage* race = races_->inPlace(); race != nullptr && race->sound() != nullptr) std::printf("%s\n", race->sound()->summary().c_str());
    if (lead_) std::printf("flow: %llu ticks, %llu of them the race's\n", static_cast<unsigned long long>(lead_->lead.ticks()), static_cast<unsigned long long>(lead_->lead.raceTicks()));
    if (screens_ != nullptr) {
      if (const ModeBandPictures::Stats* band = screens_->modeBandStats(); band != nullptr && band->writes != 0) {
        std::printf("menus: %s\n", band->summary().c_str());
      }
    }
    printSummary(totals.value, ended.ticks, ended.replayHash, *presenter_, *device_);
    if (!logProblem.empty()) return reportError("the frame log: " + logProblem);
    return raceExitCode(totals.value.verdict, options_.expect);
  }

  // The controller's motors, which the first race is made with before the window's host exists (`rumble_` forwards to it once there is one); none when the vibration is off.
  RumbleSink* rumbleSink() { return options_.vibration() == Vibration::On ? &rumble_ : nullptr; }

  const RaceOptions& options_;
  DialogProblemSink problems_{options_.playedByHand()};   // a race given up for want of memory is told here (a dialog in a run someone plays), and the flow goes back to the menus
  RaceOptions sized_;   // the options with the picture's size and the threads the races take
  RaceRecordings recordings_;
  PreciseClock clock_;
  std::unique_ptr<LaunchSplash> splash_;   // the launch window, from the start of `run` until the window is shown
  std::unique_ptr<Window> window_;
  std::optional<FlowRun> flowRun_;   // the flow's run: the screens' data, the demo selector's first plan, the default race's start word and HUD art (no race: P2, P3)
  std::unique_ptr<MenuSound> screenSound_;   // the logo's, the title's and the menus' sound (made at the start); before the sound output, which lends it the ring and takes it back when it goes
  RumbleRelay rumble_;
  std::unique_ptr<rhi::Device> device_;
  std::unique_ptr<rhi::Swapchain> chain_;
  std::optional<render::FrameRecorder> recorder_;
  std::unique_ptr<render::FrameRecorder> demoRecorder_;
  std::unique_ptr<MenuLoader> menuLoader_;   // the game's menus, from the worker: their data, career and parts; before the recorder that draws their pictures (which only reads the sheets the setup holds)
  // Made when the menus arrive (`arrive`), declared here, before the guard, so that they are released with the GPU idle.
  std::optional<render::MenuRecorder> menuArtRecorder_;   // the game's menus' pictures
  std::unique_ptr<MenuScenePainter> menuPainter_;          // their 3D scenes (after the recorder it draws the 2D with: released before it)
  std::unique_ptr<ScreenPictures> screens_;
  std::optional<FlushOnExit> flush_;
  std::optional<CinematicLive> cinematic_;   // the opening cinematic's plan, pictures and stage (its scene is dropped and loaded again, P4; the stage is released before the pictures it draws through)
  render::Settings cinematicSettings_;             // what the city is loaded for
  std::optional<render::SwapchainPresenter> presenter_;
  SoundOutput sound_;   // after the flow's run, so that the ring and the device go before the music that borrows the ring; before the races, whose sound writes to the ring
  std::optional<Log> log_;
  std::optional<RecorderSink> pictures_;
  std::optional<WindowHost> host_;
  std::optional<RecorderSceneGpu> demoGpu_;
  std::optional<DemoStage> stage_;
  std::optional<RecorderSceneGpu> playerGpu_;
  std::unique_ptr<FlowLead> lead_;
  std::optional<RunRaces> races_;   // last: released first (see the comment of the class)
};

int run(const RaceOptions& options) { return LiveRun(options).run(); }

}  // namespace

int runLive(const RaceOptions& options, FailureSlot& failures) { return guarded(run, options, failures); }

}  // namespace kamata::host::live
