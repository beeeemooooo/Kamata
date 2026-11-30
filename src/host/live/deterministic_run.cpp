#include "host/apply_settings.h"
#include "host/live/deterministic_run.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

#include "core/hash.h"
#include "core/png_writer.h"
#include "host/live/checking_sink.h"
#include "host/live/device_support.h"
#include "host/ray_tracing_load.h"
#include "host/live/recorder_sink.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/race_command.h"
#include "host/race_loop.h"
#include "host/steady_clock.h"
#include "render/execute/readback.h"
#include "render/frame/frame_recorder.h"
#include "render/present/deterministic_presenter.h"
#include "render/present/plan/pacer.h"

namespace kamata::host::live {

namespace {

// No window: nothing to handle, the size never changes, no controls (the pads are the replay's).
class NoWindow final : public LoopHost {
 public:
  bool pump(std::uint64_t, bool) override { return true; }
  core::Outcome<SizeFollow> follow() override { return core::Outcome<SizeFollow>::success({}); }
  void idle() override {}
  ControlState controls() override { return {}; }
};

class NoLog final : public FrameLogger {
 public:
  void submitted(const render::FrameLogRecord&, std::uint64_t) override {}
};

// The tick the loop stops after: `--shot T` runs ticks 0 to T (T + 1 of them), otherwise the whole source (or `--ticks`). Fails for a shot past the end of the source.
core::Outcome<std::uint64_t> tickLimit(const RaceOptions& options, std::uint64_t available) {
  using Result = core::Outcome<std::uint64_t>;
  if (!options.shot) return Result::success(std::min(available, options.maxTicks));
  if (*options.shot >= available) return Result::failure("--shot " + std::to_string(*options.shot) + " is past the race's last tick (" + std::to_string(available) + " ticks)");
  return Result::success(*options.shot + 1);
}

int runPrepared(core::Outcome<PreparedRace> race, const RaceOptions& options, SteadyClock& clock) {
  const std::uint32_t picturesPerTick = options.picturesPerTick.value_or(1);
  if (!race.ok()) return reportError(race.error);
  std::printf("%s\n", describeLoad(race.value, options.threads).c_str());
  const auto limit = tickLimit(options, race.value.source.ticks());
  if (!limit.ok()) return reportError(limit.error);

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
  RaceStage stage(std::move(race.value), nullptr, false);   // the race the loop runs: no controller, no recording (a run that must be reproducible)
  const auto decided = chooseRayTracingFor(stage.frames(), device.value->caps().rayQuery, /*refuseDowngrade=*/true);   // K9: decided before the scene is uploaded (the reflections' mip levels are made by the decision and must be in the upload)
  if (!decided.ok()) return reportError(decided.error);
  const render::RtOptions rayTracing = decided.value;
  render::FrameRecorder recorder(*device.value, stage.frames().scene(), stage.frames().hudArt().sheets, options.width, options.height, clock, carriedAntiAliasing(options));
  recorder.setFixedPictureInterval(1.0f / static_cast<float>(render::kTicksPerSecond * picturesPerTick));   // the vendor resolve's frame time is the tick's share, not the wall clock's (reproducible)
  if (rayTracing.enabled) recorder.enableRayTracing(stage.frames().scene(), rayTracing, stage.frames().rayTracingTable());   // K9: only with --ray-shadows or --ray-reflections
  if (options.sceneParts) recorder.setSceneParts(*options.sceneParts, options.sceneMinWeight);   // (a shot of a busy picture in one list and in parts is the same picture: the check of the parts on a real race)
  checkReflectionMipsUploaded(recorder, stage.frames(), rayTracing);
  stage.frames().releaseTexels();   // the recorder has uploaded them, as the window's run does
  FlushOnExit flush(*device.value, options.debugReport);   // after the recorder: the GPU is idle before the recorder is released, on every way out
  if (recorder.antiAliasing() != carriedAntiAliasing(options)) std::printf("anti-aliasing: %s was asked for and is not available (%s): the own TAA is used\n", antiAliasingName(carriedAntiAliasing(options)), recorder.antiAliasingNote().c_str());
  std::printf("device: %s, %ux%u, %zu pipelines, %u pictures to a tick on a counter clock\n", device.value->adapterName().c_str(), options.width, options.height, recorder.pipelineCount(),
              picturesPerTick);
  std::printf("%s\n", stencilReferenceReport(device.value->caps().shaderStencilRef, recorder.stencilFromShader()).c_str());

  core::CounterClock display;
  render::DeterministicPresenter presenter(render::fixedPacing(picturesPerTick), display, target);
  RecorderSink recorded(recorder, presenter, rhi::UseCopySrc);
  CheckingSink checking(recorder, presenter, rhi::UseCopySrc, render::jittered(stage.frames().settings()));
  FrameSink& pictures = options.checkInputs ? static_cast<FrameSink&>(checking) : static_cast<FrameSink&>(recorded);
  NoWindow window;
  NoLog log;
  const RaceLoop loop{.race = &stage,
                      .pacer = presenter,
                      .sink = pictures,
                      .host = window,
                      .log = log,
                      .clock = clock,
                      .limit = limit.value};
  const auto totals = runRaceLoop(loop);
  if (!totals.ok()) return reportError(totals.error);
  device.value->flush();
  if (recorder.antiAliasing() != carriedAntiAliasing(options)) std::printf("anti-aliasing: fell back to the own TAA during the run (%s)\n", recorder.antiAliasingNote().c_str());
  std::printf("deterministic run: %llu pictures drawn (%llu with no camera), %llu ticks; replay hash %s\n", static_cast<unsigned long long>(totals.value.pictures),
              static_cast<unsigned long long>(totals.value.blank), static_cast<unsigned long long>(totals.value.ticks), core::toHex16(totals.value.replay.value()).c_str());

  if (stage.sound() != nullptr) std::printf("%s\n", stage.sound()->summary().c_str());
  if (options.checkInputs) std::printf("inputs of the temporal resolve checked on %llu pictures: the colour with light and a picture, the vectors numbers, the projection jittered, the HUD a race HUD\n", static_cast<unsigned long long>(checking.checked()));
  if (options.shot) {
    // The picture is the last one drawn: it is tick T's only when the race got there.
    if (!totals.value.verdict.refusal.empty()) return reportError("--shot " + std::to_string(*options.shot) + ": the race stopped first: " + totals.value.verdict.refusal);
    if (totals.value.ticks != *options.shot + 1 || totals.value.pictures == 0) return reportError("--shot " + std::to_string(*options.shot) + ": no picture of that tick was drawn");
    const std::vector<std::uint8_t> image = render::readTexture(*device.value, *target);
    if (const core::Status written = core::writePng(options.out, options.width, options.height, image); !written.ok()) return reportError(written.error);
    std::printf("shot: tick %llu, %s, %ux%u on %s, pixel hash %s%s\n", static_cast<unsigned long long>(*options.shot), options.out.c_str(), options.width, options.height,
                device.value->adapterName().c_str(), core::toHex16(core::fnv1a64(image.data(), image.size())).c_str(),
                totals.value.lastBlank ? " (black: the race has no camera at that tick)" : "");
  }
  return raceExitCode(totals.value.verdict, options.expect);
}

int run(const RaceOptions& options) {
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
