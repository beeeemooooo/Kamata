#include "commands/demo_draw_command.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "host/demo_plan.h"
#include "host/demo_race.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/ray_tracing_load.h"
#include "host/steady_clock.h"
#include "host/live/device_support.h"
#include "load/disc_game.h"
#include "render/frame/frame_recorder.h"
#include "render/present/plan/pacer.h"
#include "rhi/error.h"

namespace kamata::tool {
namespace {

void printUsage() {
  std::fputs("usage: kamatatool demo-draw <disc: CHD or folder> --tick N --out <file.png> [--demo N] [--size WxH] [--adapter name] [--no-debug] [--scene-parts N] [--scene-part-weight N] [--rt-lighting] [--ray-reflections] [--texture-compression] [--taa] [--dev-car-split on|off] [--gpu-bench N]\n", stderr);
  std::fputs("       kamatatool demo-draw <disc> --ticks A-B --out <stem> [--demo N] [--size WxH] [--taa] ...: one run steps the demo once and writes the picture of every tick A to B to <stem>-<tick, 6 digits>.png (footage; developer only)\n", stderr);
  std::fputs("  --taa: the temporal anti-aliasing of the deterministic race run (the picture interval is the tick's, 1/60 s), on consecutive ticks; its history is warmed up on the 4 ticks before the first picture (drawn, not written; a --tick N is warmed up the same way). Without it the temporal resolve is off, as it always was\n", stderr);
  std::fputs(kSceneOptionsUsage, stderr);
  std::fputs(kCarSplitUsage, stderr);
}

// The plan of demo `demoNumber` (1 to 7): the selector's pick with the executable's ramps and cars, as the attract loop makes it. False, with the error printed, when the disc cannot give them.
bool demoPlanOf(const std::string& disc, std::uint32_t demoNumber, host::DemoPlan& plan) {
  auto game = load::DiscGame::open(std::filesystem::path(disc));
  const auto ramps = game.ok() ? game.value->demoRamps() : core::Outcome<std::array<std::int32_t, assets::kDemoRampWords>>::failure(game.error);
  if (!ramps.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", ramps.error.c_str());
    return false;
  }
  const auto demoCars = game.value->demoCars();
  if (!demoCars.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", demoCars.error.c_str());
    return false;
  }
  host::DemoPlanner planner(ramps.value, demoCars.value);
  for (std::uint32_t n = 0; n < demoNumber; ++n) plan = planner.next();
  return true;
}

// What the command line asks for: the demo, the scene choice, the race's graphics switches, the pictures' ticks and the shared shot options.
struct DemoDrawArgs {
  std::uint32_t demoNumber = 1;   // the demo of the attract loop, 1 to 7 in the selector's order
  SceneChoice scene;              // as the window's options: one list unless asked
  host::RaceOptions race;
  ShotOptions options;            // `from` to `field`: the ticks whose pictures are written (one unless `ranged`)
  bool taa = false;               // --taa: the temporal resolve on consecutive ticks
  bool ranged = false;            // --ticks A-B: a series of pictures, `--out` its stem
  std::optional<bool> carSplit;   // --dev-car-split on|off: the developer's switch of the device (`rhi::DeviceOptions::carSplit`), as the window's; not given, the backend's default
  std::uint32_t gpuBench = 0;     // --gpu-bench N: the last tick's picture drawn N more times, with the GPU times of its passes (the first picture's too: the scene's first use)
};

// The GPU times of the scopes of the pictures recorded since the last call, by pass name, in milliseconds; `total` their sum.
struct PassMs {
  double scene = 0.0, post = 0.0, total = 0.0;
};
PassMs takePassMs(rhi::Device& gpu) {
  std::vector<rhi::ScopeTime> times;
  gpu.takeScopeTimes(times);
  PassMs ms;
  for (const rhi::ScopeTime& t : times) {
    const double v = static_cast<double>(t.ns) / 1.0e6;
    if (std::string_view(t.name) == "scene") ms.scene += v;
    if (std::string_view(t.name) == "post") ms.post += v;
    ms.total += v;
  }
  return ms;
}

double medianOf(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

// False, with the usage printed, when the arguments are refused.
bool parseDemoDrawArgs(std::span<const std::string_view> args, DemoDrawArgs& parsed) {
  // The demo's own options are `--tick N` and `--ticks A-B`; the rest is the shared shot options, to which the tick is handed as the field they call it.
  std::vector<std::string> own;
  std::uint32_t firstTick = 0, lastTick = 0;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--rt-lighting") {   // the window's graphics switches: the demo as that setting draws it
      parsed.race.lighting = render::Lighting::Rt;
      continue;
    }
    if (args[i] == "--ray-reflections") {
      parsed.race.rayReflections = true;
      continue;
    }
    if (args[i] == "--texture-compression") {   // the scene's textures as BC7 with an exact alpha (render/texture_codec), encoded on the GPU
      parsed.race.textureCompression = true;
      continue;
    }
    if (args[i] == "--demo") {
      if (i + 1 >= args.size() || !parseCount(args[i + 1], 1, 7, parsed.demoNumber)) {
        printUsage();
        return false;
      }
      ++i;
      continue;
    }
    if (args[i] == "--taa") {
      parsed.taa = true;
      continue;
    }
    if (args[i] == "--gpu-bench") {
      if (i + 1 >= args.size() || !parseCount(args[i + 1], 1, 100000, parsed.gpuBench)) {
        printUsage();
        return false;
      }
      ++i;
      continue;
    }
    if (const SceneOptionRead read = readCarSplit(args, i, parsed.carSplit); read != SceneOptionRead::NotOne) {
      if (read == SceneOptionRead::Refused) {
        printUsage();
        return false;
      }
      continue;
    }
    if (args[i] == "--ticks") {
      if (i + 1 >= args.size() || parsed.ranged || !parseRange(args[i + 1], firstTick, lastTick)) {
        printUsage();
        return false;
      }
      parsed.ranged = true;
      ++i;
      continue;
    }
    if (const SceneOptionRead read = readSceneOption(args, i, parsed.scene); read != SceneOptionRead::NotOne) {
      if (read == SceneOptionRead::Refused) {
        printUsage();
        return false;
      }
      continue;
    }
    own.emplace_back(args[i] == "--tick" && i + 1 < args.size() ? "--field" : std::string(args[i]));
  }
  if (parsed.ranged) {   // the shared options call the last tick of a range the field and the first the `--from`
    for (const std::string& part : {std::string("--field"), std::to_string(lastTick), std::string("--from"), std::to_string(firstTick)}) own.push_back(part);
  }
  const std::vector<std::string_view> shared(own.begin(), own.end());
  if (!parseShotOptions(shared, parsed.options) || (!parsed.ranged && parsed.options.from != parsed.options.field)) {
    printUsage();
    return false;
  }
  parsed.race.width = parsed.options.width;
  parsed.race.height = parsed.options.height;
  parsed.race.temporal = parsed.taa;   // off unless --taa: the pictures and hashes of the single tick are what they were
  return true;
}

// Steps the demo once and draws the ticks `options.from` to `options.field` (with `ranged`, each to its numbered file; else the one to `--out`). The exit code.
int drawTicks(host::PreparedRace& prepared, const host::DemoPlan& plan, const DemoDrawArgs& parsed, const host::SteadyClock& clock) {
  const ShotOptions& options = parsed.options;
  const SceneChoice& scene = parsed.scene;
  host::RaceSession& session = *prepared.session;
  // With --taa the temporal history is made by the ticks before the first picture: they are drawn and not written.
  constexpr std::uint32_t kWarmUpTicks = 4;
  const std::uint32_t firstDrawn = !parsed.taa ? options.from : options.from > kWarmUpTicks ? options.from - kWarmUpTicks : 0;
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    device.carSplit = parsed.carSplit;
    device.passTimings = parsed.gpuBench > 0;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), device);
    // The ray-tracing decision comes before the frames are built (they carry its record) and before the scene is uploaded, as in every race run.
    const auto textureEncoder = host::live::textureEncoderFor(parsed.race.textureCompression, options.adapter);
    const auto decided = host::decideSceneLoadFor(*prepared.frames, gpu->caps().rayQuery, /*refuseDowngrade=*/true, host::TextureCompressionLoad{gpu->supports(rhi::Format::BC7, rhi::FormatSample), textureEncoder.get()});
    if (!decided.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", decided.error.c_str());
      return kExitError;
    }
    render::FrameRecorder recorder(*gpu, prepared.frames->scene(), prepared.frames->hudArt().sheets, options.width, options.height, clock, render::deterministicAa());
    recorder.setSceneParts(scene.parts, scene.minWeight);
    if (decided.value.enabled) recorder.enableRayTracing(prepared.frames->scene(), decided.value, prepared.frames->rayTracingTable());
    if (parsed.taa) recorder.setFixedPictureInterval(1.0f / static_cast<float>(render::kTicksPerSecond));   // the tick's share, as the deterministic race run sets it (reproducible)
    const auto output = gpu->createTexture(shotOutputDesc(options, "demo-draw output"));
    for (std::uint32_t tick = 0; tick <= options.field; ++tick) {
      const auto stepped = session.stepDemo(host::demoTickInput(tick, plan.frameWord), false);
      if (!stepped.ok() || (stepped.value && tick < options.field)) {
        std::fprintf(stderr, "kamatatool: the demo %s at its tick %u\n", stepped.ok() ? "is over" : stepped.error.c_str(), tick);
        return kExitError;
      }
      if (tick < firstDrawn) continue;
      const auto stream = prepared.frames->build(session.previous(), session.current(), 1.0f);
      if (!stream.ok()) {
        std::fprintf(stderr, "kamatatool: %s\n", stream.error.c_str());
        return kExitError;
      }
      const auto fence = stream.value != nullptr ? recorder.record(*stream.value, *output, rhi::UseCopySrc) : recorder.recordBlank(*output, rhi::UseCopySrc);
      if (!fence.ok()) {
        std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str());
        return kExitError;
      }
      if (tick < options.from) continue;   // a warm-up tick
      gpu->flush();
      const PassMs first = parsed.gpuBench > 0 ? takePassMs(*gpu) : PassMs{};
      ShotOptions written = options;
      if (parsed.ranged) written.out = seriesFile(options.out, tick);
      const auto pixels = writeShot(*gpu, *output, written);
      if (!pixels.ok()) {
        std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
        return kExitError;
      }
      const view::ScreenFadeFact& fade = session.current().views[0].screenFade.fades[0];
      std::printf("%s on %s: demo tick %u, %ux%u, fade alpha %u (%u, %u, %u), cars %d, pixel hash %s%s\n", written.out.c_str(), gpu->adapterName().c_str(), tick, options.width,
                  options.height, static_cast<unsigned>(fade.alpha), static_cast<unsigned>(fade.colour[0]), static_cast<unsigned>(fade.colour[1]), static_cast<unsigned>(fade.colour[2]),
                  static_cast<int>(session.current().views[0].carCount), core::toHex16(pixels.value).c_str(), stream.value == nullptr ? " (black: no camera)" : "");
      if (parsed.gpuBench == 0 || stream.value == nullptr) continue;
      takePassMs(*gpu);   // (the shot's read-back)
      std::vector<double> scene, post, total;
      for (std::uint32_t n = 0; n < parsed.gpuBench; ++n) {
        if (const auto again = recorder.record(*stream.value, *output, rhi::UseCopySrc); !again.ok()) {
          std::fprintf(stderr, "kamatatool: %s\n", again.error.c_str());
          return kExitError;
        }
        gpu->flush();
        const PassMs ms = takePassMs(*gpu);
        scene.push_back(ms.scene);
        post.push_back(ms.post);
        total.push_back(ms.total);
      }
      std::printf("gpu bench tick %u: first picture scene %.3f post %.3f all scopes %.3f ms; %u more: median scene %.3f post %.3f all scopes %.3f ms; second picture scene %.3f\n", tick, first.scene, first.post, first.total,
                  parsed.gpuBench, medianOf(scene), medianOf(post), medianOf(total), scene.front());
    }
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace

int runDemoDraw(std::span<const std::string_view> args) {
  DemoDrawArgs parsed;
  if (!parseDemoDrawArgs(args, parsed)) return kExitError;
  const std::uint32_t demoNumber = parsed.demoNumber;
  const ShotOptions& options = parsed.options;
  const host::SteadyClock clock;
  // The demo's plan: the selector's pick with the executable's table.
  host::DemoPlan plan;
  if (!demoPlanOf(options.disc, demoNumber, plan)) return kExitError;
  // The frame word at the demo's first tick is the flow's (the wait sets it); the oracle's four, from the attract's untouched loop, stand in for a picture with no flow (the later demos take the first's).
  constexpr std::uint32_t kOracleFrameWords[4] = {4602, 17002, 29402, 41807};
  plan.frameWord = kOracleFrameWords[demoNumber <= 4 ? demoNumber - 1 : 0];
  auto prepared = host::prepareDemoRace(parsed.race, options.disc, clock, plan);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", prepared.error.c_str());
    return kExitError;
  }
  return drawTicks(prepared.value, plan, parsed, clock);
}

}  // namespace kamata::tool
