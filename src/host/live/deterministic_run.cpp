#include "host/apply_settings.h"
#include "host/live/deterministic_run.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/timing.h"
#include "core/hash.h"
#include "core/wav_bytes.h"
#include "host/file_bytes.h"
#include "host/live/checking_sink.h"
#include "host/live/device_support.h"
#include "host/live/overlay_pictures.h"
#include "host/live/picture_file.h"
#include "host/menu_script.h"
#include "host/run_hold.h"
#include "host/settings_overlay.h"
#include "host/live/shot_range_sink.h"
#include "host/picture_series.h"
#include "host/view_presses.h"
#include "host/ray_tracing_load.h"
#include "host/live/recorder_sink.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/race_command.h"
#include "host/race_loop.h"
#include "host/steady_clock.h"
#include "render/frame/frame_recorder.h"
#include "render/present/deterministic_presenter.h"
#include "render/present/plan/pacer.h"
#include "render/raytrace/rt_material_palette.h"

namespace kamata::host::live {

namespace {

// No window: nothing to handle, the size never changes, no controls (the pads are the replay's). `beforeHold`, when given, runs once a picture where a window's pump would (the settings menu's script, `--settings-menu-at`).
class NoWindow final : public LoopHost {
 public:
  explicit NoWindow(std::function<void()> beforeHold = {}) : beforeHold_(std::move(beforeHold)) {}
  bool pump(std::uint64_t, bool) override {
    if (beforeHold_) beforeHold_();
    return true;
  }
  core::Outcome<SizeFollow> follow() override { return core::Outcome<SizeFollow>::success({}); }
  void idle() override {}
  ControlState controls() override { return {}; }

 private:
  std::function<void()> beforeHold_;
};

// `--settings-menu-at` on the deterministic run: the settings menu opened by the script at a tick, drawn over the picture on the offscreen target; nothing is written (no file) and nothing changes live (no window). Made after the
// device and before the guard that idles it, so the menu's recorder is released with the GPU idle.
class MenuHarness {
 public:
  MenuHarness(const RaceOptions& options, rhi::Device& device, RunHold& hold, const RaceStage& stage)
      : script_(*options.settingsMenuAt), stage_(stage), overlay_(initOf(options, device, hold)), pictures_(discPath(options), std::max(1u, options.threads), overlay_) {}

  core::Status ready(rhi::Device& device) { return pictures_.waitAndMake(device); }
  OverlaySource& source() { return pictures_; }
  // Once a picture, where a window's pump would be.
  void advance() {
    if (const std::optional<OverlayKey> key = script_.advance(stage_.ticks())) overlay_.press(*key);
  }

 private:
  static SettingsOverlayInit initOf(const RaceOptions& options, rhi::Device& device, RunHold& hold) {
    SettingsOverlayInit init;
    init.menu.rayQueries = device.caps().rayQuery;
    init.menu.written = defaultWrittenValues();
    init.hold = &hold;
    init.pacing = {options.rate, options.vrr};
    return init;
  }

  MenuScript script_;
  const RaceStage& stage_;
  SettingsOverlay overlay_;
  OverlayPictures pictures_;
};

class NoLog final : public FrameLogger {
 public:
  void submitted(const render::FrameLogRecord&, std::uint64_t) override {}
};

// The tick the loop stops after: `--shot T` runs ticks 0 to T (T + 1 of them), `--shot-range A-B` ticks 0 to B, otherwise the whole source (or `--ticks`). Fails for a shot past the end of the source.
core::Outcome<std::uint64_t> tickLimit(const RaceOptions& options, std::uint64_t available) {
  using Result = core::Outcome<std::uint64_t>;
  if (options.shotRange) {
    if (options.shotRange->last >= available) return Result::failure("--shot-range " + describe(*options.shotRange) + " is past the race's last tick (" + std::to_string(available) + " ticks)");
    return Result::success(options.shotRange->last + 1);
  }
  if (!options.shot) return Result::success(std::min(available, options.maxTicks));
  if (*options.shot >= available) return Result::failure("--shot " + std::to_string(*options.shot) + " is past the race's last tick (" + std::to_string(available) + " ticks)");
  return Result::success(*options.shot + 1);
}

// What the run writes besides its hashes: the picture of `--shot`, the pictures of `--shot-range` and the WAV of `--sound-out`. Made before the race's stage, which it must outlive (the sound's capture is the stage's worker's until the
// tail is joined).
class RunOutputs {
 public:
  // `materialsView`: `--rt-debug materials`, whose shot is the ray-traced material-class view instead of the frame.
  RunOutputs(const RaceOptions& options, bool materialsView) : options_(options), materialsView_(materialsView) {}

  // The sink the loop draws through: `drawn`, or `drawn` wrapped by the range's sink.
  FrameSink& sinkOver(FrameSink& drawn, rhi::Device& device, rhi::Texture& target, const RaceStage& stage, std::uint32_t picturesPerTick) {
    if (!options_.shotRange) return drawn;
    range_.emplace(drawn, device, target, [&stage] { return stage.ticks(); }, *options_.shotRange, picturesPerTick, PictureSeries{options_.out, options_.width, options_.height});
    return *range_;
  }

  // Starts keeping the sound the stage's race makes (`--sound-out`).
  core::Status captureSound(RaceStage& stage) {
    if (options_.soundOut.empty()) return core::done();
    if (stage.sound() == nullptr) return core::failed("--sound-out: the race has no sound");
    stage.sound()->captureInto(&mixed_);
    return core::done();
  }

  // After the loop: stops the capture (the tail is joined first, so that nothing writes `mixed_` any more), then writes and reports what was asked for. `debugPicture` is the recorder's material-class view (null when none was
  // drawn), read only with `materialsView`. The exit code of a failure, or 0.
  int finish(rhi::Device& device, rhi::Texture& target, rhi::Texture* debugPicture, RaceStage& stage, const LoopTotals& totals) {
    stage.joinTail();
    if (!options_.soundOut.empty()) stage.sound()->captureInto(nullptr);
    if (options_.shot) {
      if (const int failed = writeShot(device, target, debugPicture, totals); failed != 0) return failed;
    }
    if (options_.shotRange) {
      if (const int failed = reportShotRange(totals); failed != 0) return failed;
    }
    return options_.soundOut.empty() ? 0 : writeSoundOut(totals.ticks);
  }

 private:
  // `--shot T`: the last picture drawn, which is tick T's only when the race got there (with `--rt-debug materials`, the view's picture, at the render size, in place of the frame). Prints the shot line.
  int writeShot(rhi::Device& device, rhi::Texture& target, rhi::Texture* debugPicture, const LoopTotals& totals) const {
    const std::string asked = "--shot " + std::to_string(*options_.shot);
    if (!totals.verdict.refusal.empty()) return reportError(asked + ": the race stopped first: " + totals.verdict.refusal);
    if (totals.ticks != *options_.shot + 1 || totals.pictures == 0) return reportError(asked + ": no picture of that tick was drawn");
    if (materialsView_ && debugPicture == nullptr) return reportError("--rt-debug materials: no view was drawn (the race has no ray-traced world)");
    rhi::Texture& shown = materialsView_ ? *debugPicture : target;
    const auto hash = writePicture(device, shown, shown.desc().w, shown.desc().h, options_.out);
    if (!hash.ok()) return reportError(hash.error);
    std::printf("shot: tick %llu, %s, %ux%u on %s, pixel hash %s%s\n", static_cast<unsigned long long>(*options_.shot), options_.out.c_str(), options_.width, options_.height, device.adapterName().c_str(),
                core::toHex16(hash.value).c_str(), totals.lastBlank ? " (black: the race has no camera at that tick)" : "");
    return 0;
  }

  // `--shot-range A-B`: the sink wrote the pictures as the ticks ran; says whether the race got to B and what was written.
  int reportShotRange(const LoopTotals& totals) const {
    const ShotRange& range = *options_.shotRange;
    const std::string asked = "--shot-range " + describe(range);
    if (!totals.verdict.refusal.empty()) return reportError(asked + ": the race stopped first: " + totals.verdict.refusal);
    const ShotRangeSummary& made = range_->summary();
    if (totals.ticks != range.last + 1 || made.written != range.last - range.first + 1) return reportError(asked + ": " + std::to_string(made.written) + " pictures were written and the race ran " + std::to_string(totals.ticks) + " ticks");
    std::printf("shot range: ticks %llu to %llu, %llu pictures to %s, %ux%u (%llu black: no camera), first pixel hash %s, last %s, all %s\n", static_cast<unsigned long long>(range.first),
                static_cast<unsigned long long>(range.last), static_cast<unsigned long long>(made.written), shotRangePath(options_.out, range.first).c_str(), options_.width, options_.height,
                static_cast<unsigned long long>(made.black), core::toHex16(made.firstHash).c_str(), core::toHex16(made.lastHash).c_str(), core::toHex16(made.chain.value()).c_str());
    return 0;
  }

  // `--sound-out`: the sound of every tick the run ran, as a WAV.
  int writeSoundOut(std::uint64_t ticks) const {
    if (const core::Status written = writeFileBytes(options_.soundOut, core::wavBytes(mixed_, 2, audio::kSampleRate)); !written.ok()) return reportError("--sound-out: " + written.error);
    std::printf("sound out: %zu samples (%zu stereo frames, %.2f s, %llu ticks) of 16-bit stereo at %u Hz to %s\n", mixed_.size(), mixed_.size() / 2, static_cast<double>(mixed_.size() / 2) / audio::kSampleRate,
                static_cast<unsigned long long>(ticks), audio::kSampleRate, options_.soundOut.c_str());
    return 0;
  }

  const RaceOptions& options_;
  const bool materialsView_;
  std::optional<ShotRangeSink> range_;   // --shot-range: reads the target back after the last picture of each tick of the range
  std::vector<std::int16_t> mixed_;      // --sound-out: the race's sound of every tick, as the mixer made it
};

int runPrepared(core::Outcome<PreparedRace> race, const RaceOptions& options, SteadyClock& clock) {
  const std::uint32_t picturesPerTick = options.picturesPerTick.value_or(1);
  if (!race.ok()) return reportError(race.error);
  std::printf("%s\n", describeLoad(race.value, options.threads).c_str());
  const auto limit = tickLimit(options, race.value.source.ticks());
  if (!limit.ok()) return reportError(limit.error);
  if (const core::Status presses = checkViewPresses(options.viewPressTicks, race.value.source, limit.value); !presses.ok()) return reportError(presses.error);

  auto device = makeDevice(options);
  if (!device.ok()) return reportError(device.error);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = options.width;
  desc.h = options.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.clear.colour[3] = 1.0f;   // the blank picture is cleared to black with alpha 1
  desc.name = "deterministic target";
  const std::shared_ptr<rhi::Texture> target = device.value->createTexture(desc);
  const std::optional<render::MaterialTable> materials = race.value.materials;   // (--rt-debug materials: the stage takes the race)
  RunOutputs outputs(options, materials.has_value());   // before the stage: it outlives the stage's worker
  RaceStage stage(std::move(race.value), nullptr, false);   // the race the loop runs: no controller, no recording (a run that must be reproducible)
  if (const core::Status sound = outputs.captureSound(stage); !sound.ok()) return reportError(sound.error);
  const std::unique_ptr<render::DeviceTextureEncoder> textureEncoder = textureEncoderFor(options.textureCompression, options.adapter);
  const auto decided = decideSceneLoadFor(stage.frames(), device.value->caps().rayQuery, /*refuseDowngrade=*/true, textureCompressionOn(*device.value, textureEncoder.get()));   // K9: decided before the scene is uploaded (the reflections' mip levels are made by the decision and must be in the upload)
  if (!decided.ok()) return reportError(decided.error);
  const render::RtOptions rayTracing = decided.value;
  render::FrameRecorder recorder(*device.value, stage.frames().scene(), stage.frames().hudArt().sheets, options.width, options.height, clock, carriedAntiAliasing(options));
  recorder.setFixedPictureInterval(1.0f / static_cast<float>(render::kTicksPerSecond * picturesPerTick));   // the vendor resolve's frame time is the tick's share, not the wall clock's (reproducible)
  if (rayTracing.enabled) recorder.enableRayTracing(stage.frames().scene(), rayTracing, stage.frames().rayTracingTable());   // K9: only with --ray-shadows or --ray-reflections
  if (const render::RtBakeStats* bake = recorder.bakeStats()) {   // RT lighting (L2a): what the load's bake of the course's light cost
    std::printf("RT lighting bake: %u vertices, GPU %.1f ms, whole call %.1f ms (lists, submit, wait), stream %.1f MiB, lamp grid %.2f MiB\n", bake->vertices, bake->gpuMs, bake->cpuMs, static_cast<double>(bake->streamBytes) / 1048576.0,
                static_cast<double>(bake->inputBytes) / 1048576.0);
  }
  if (rayTracing.enabled && materials) {   // RT M4: the shot's picture is the material-class view; its palette reaches the GPU here and only here
    recorder.setRayTracingDebug(render::RtDebugView::Classes, render::rtMaterialPalette(stage.frames().scene(), *materials));
    std::fputs(render::rtMaterialLegend().c_str(), stdout);
    std::printf("material table: course %zu, %zu course keys and %zu car textures; unclassified: %zu course keys, %zu car textures, %zu other textures\n", materials->course, materials->courseKeys, materials->carTextures, materials->unclassifiedCourse.size(), materials->unclassifiedCar.size(),
                materials->unclassifiedOther.size());
    for (const std::string& name : materials->unclassifiedOther) std::printf("  %s\n", name.c_str());
    for (const std::string& name : materials->unclassifiedCar) std::printf("  %s\n", name.c_str());
    for (const std::string& name : materials->unclassifiedCourse) std::printf("  %s\n", name.c_str());
  }
  if (options.sceneParts) recorder.setSceneParts(*options.sceneParts, options.sceneMinWeight);   // (a shot of a busy picture in one list and in parts is the same picture: the check of the parts on a real race)
  checkSceneMipsUploaded(recorder, stage.frames(), rayTracing);
  stage.frames().releaseTexels();   // the recorder has uploaded them, as the window's run does
  RunHold hold;
  std::optional<MenuHarness> menu;   // after the recorder, before the guard (see the class)
  if (options.settingsMenuAt) {
    menu.emplace(options, *device.value, hold, stage);
    if (const core::Status made = menu->ready(*device.value); !made.ok()) return reportError(made.error);
  }
  FlushOnExit flush(*device.value, options.debugReport);   // after the recorder: the GPU is idle before the recorder is released, on every way out
  if (recorder.antiAliasing() != carriedAntiAliasing(options)) std::printf("anti-aliasing: %s was asked for and is not available (%s): the own TAA is used\n", antiAliasingName(carriedAntiAliasing(options)), recorder.antiAliasingNote().c_str());
  std::printf("device: %s, %ux%u, %zu pipelines, %u pictures to a tick on a counter clock\n", device.value->adapterName().c_str(), options.width, options.height, recorder.pipelineCount(),
              picturesPerTick);
  std::printf("%s\n", stencilReferenceReport(device.value->caps().shaderStencilRef, recorder.stencilFromShader()).c_str());

  core::CounterClock display;
  render::DeterministicPresenter presenter(render::fixedPacing(picturesPerTick), display, target);
  RecorderSink recorded(recorder, presenter, rhi::UseCopySrc);
  CheckingSink checking(recorder, presenter, rhi::UseCopySrc, render::jittered(stage.frames().settings()));
  FrameSink& drawn = options.checkInputs ? static_cast<FrameSink&>(checking) : static_cast<FrameSink&>(recorded);
  FrameSink& pictures = outputs.sinkOver(drawn, *device.value, *target, stage, picturesPerTick);
  NoWindow window(menu ? std::function<void()>([&menu] { menu->advance(); }) : std::function<void()>());
  NoLog log;
  const RaceLoop loop{.race = &stage,
                      .pacer = presenter,
                      .sink = pictures,
                      .host = window,
                      .log = log,
                      .clock = clock,
                      .limit = limit.value,
                      .hold = menu ? &hold : nullptr,
                      .overlay = menu ? &menu->source() : nullptr};
  const auto totals = runRaceLoop(loop);
  if (!totals.ok()) return reportError(totals.error);
  device.value->flush();
  if (recorder.antiAliasing() != carriedAntiAliasing(options)) std::printf("anti-aliasing: fell back to the own TAA during the run (%s)\n", recorder.antiAliasingNote().c_str());
  std::printf("deterministic run: %llu pictures drawn (%llu with no camera), %llu ticks; replay hash %s\n", static_cast<unsigned long long>(totals.value.pictures),
              static_cast<unsigned long long>(totals.value.blank), static_cast<unsigned long long>(totals.value.ticks), core::toHex16(totals.value.replay.value()).c_str());

  if (const render::RtSceneState& rt = stage.frames().rayTracingState(); rt.sunSeeded) {   // RT lighting (L2a): the sun derived at load against what the per-frame rule chose on the first frame outside a tunnel
    std::printf("RT lighting sun check: the game's sun at load (%.6f, %.6f, %.6f); first frame (%s%.6f, %.6f, %.6f) -> %s\n", rt.gameSun.x, rt.gameSun.y, rt.gameSun.z, rt.firstFrameSunKnown ? "" : "none yet: ", rt.firstFrameSun.x,
                rt.firstFrameSun.y, rt.firstFrameSun.z, !rt.firstFrameSunKnown ? "not checked" : (rt.gameSun.x == rt.firstFrameSun.x && rt.gameSun.y == rt.firstFrameSun.y && rt.gameSun.z == rt.firstFrameSun.z) ? "equal" : "DIFFERENT");
  }
  if (stage.sound() != nullptr) std::printf("%s\n", stage.sound()->summary().c_str());
  if (options.checkInputs) std::printf("inputs of the temporal resolve checked on %llu pictures: the colour with light and a picture, the vectors numbers, the projection jittered, the HUD a race HUD\n", static_cast<unsigned long long>(checking.checked()));
  const std::shared_ptr<rhi::Texture> debugPicture = materials ? recorder.rayTracingDebugPicture() : nullptr;   // (--rt-debug materials: the view's picture, at the render size)
  if (const int failed = outputs.finish(*device.value, *target, debugPicture.get(), stage, totals.value); failed != 0) return failed;
  return raceExitCode(totals.value.verdict, options.expect);
}

int run(const RaceOptions& options) {
  // A long run must not end at a file it cannot write; the folders of the files are made now.
  if (options.shotRange) {
    if (const core::Status writable = checkWritable(shotRangePath(options.out, options.shotRange->first)); !writable.ok()) return reportError("--shot-range: " + writable.error);
  }
  if (!options.soundOut.empty()) {
    if (const core::Status writable = checkWritable(options.soundOut); !writable.ok()) return reportError("--sound-out: " + writable.error);
  }
  SteadyClock clock;
  return runPrepared(prepareRace(options, discPath(options), clock), options, clock);
}

}  // namespace

int runDeterministic(const RaceOptions& options, FailureSlot& failures) { return guarded(run, options, failures); }

int runDeterministicRaceOf(const RaceStart& start, const RaceOptions& options) {
  SteadyClock clock;
  return runPrepared(prepareDesignedRace(start, options, discPath(options), clock), options, clock);   // the caller's guard (`guarded`) reports a device failure
}

}  // namespace kamata::host::live
