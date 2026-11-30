#include "commands/demo_draw_command.h"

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
#include "host/prepared_race.h"
#include "host/steady_clock.h"
#include "load/disc_game.h"
#include "render/frame/frame_recorder.h"
#include "rhi/error.h"

namespace kamata::tool {
namespace {

void printUsage() {
  std::fputs("usage: kamatatool demo-draw <disc: CHD or folder> --tick N --out <file.png> [--demo N] [--size WxH] [--adapter name] [--no-debug] [--scene-parts N] [--scene-part-weight N]\n", stderr);
  std::fputs(kSceneOptionsUsage, stderr);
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

}  // namespace

int runDemoDraw(std::span<const std::string_view> args) {
  // The demo's own option is `--tick N`; the rest is the shared shot options, to which the tick is handed as the field they call it.
  std::vector<std::string> own;
  std::uint32_t demoNumber = 1;   // the demo of the attract loop, 1 to 7 in the selector's order
  SceneChoice scene;              // as the window's options: one list unless asked
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--demo") {
      if (i + 1 >= args.size() || !parseCount(args[i + 1], 1, 7, demoNumber)) {
        printUsage();
        return kExitError;
      }
      ++i;
      continue;
    }
    if (const SceneOptionRead read = readSceneOption(args, i, scene); read != SceneOptionRead::NotOne) {
      if (read == SceneOptionRead::Refused) {
        printUsage();
        return kExitError;
      }
      continue;
    }
    own.emplace_back(args[i] == "--tick" && i + 1 < args.size() ? "--field" : std::string(args[i]));
  }
  const std::vector<std::string_view> shared(own.begin(), own.end());
  ShotOptions options;
  if (!parseShotOptions(shared, options) || options.from != options.field) {
    printUsage();
    return kExitError;
  }
  host::RaceOptions race;
  race.width = options.width;
  race.height = options.height;
  race.temporal = false;
  const host::SteadyClock clock;
  // The demo's plan: the selector's pick with the executable's table.
  host::DemoPlan plan;
  if (!demoPlanOf(options.disc, demoNumber, plan)) return kExitError;
  // The frame word at the demo's first tick is the flow's (the wait sets it); the oracle's four, from the attract's untouched loop, stand in for a picture with no flow (the later demos take the first's).
  constexpr std::uint32_t kOracleFrameWords[4] = {4602, 17002, 29402, 41807};
  plan.frameWord = kOracleFrameWords[demoNumber <= 4 ? demoNumber - 1 : 0];
  auto prepared = host::prepareDemoRace(race, options.disc, clock, plan);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", prepared.error.c_str());
    return kExitError;
  }
  host::RaceSession& session = *prepared.value.session;
  for (std::uint32_t tick = 0; tick <= options.field; ++tick) {
    const auto stepped = session.stepDemo(host::demoTickInput(tick, plan.frameWord), false);
    if (!stepped.ok() || (stepped.value && tick < options.field)) {
      std::fprintf(stderr, "kamatatool: the demo %s at its tick %u\n", stepped.ok() ? "is over" : stepped.error.c_str(), tick);
      return kExitError;
    }
  }
  const auto stream = prepared.value.frames->build(session.previous(), session.current(), 1.0f);
  if (!stream.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", stream.error.c_str());
    return kExitError;
  }
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::Backend::D3D12, device);
    render::FrameRecorder recorder(*gpu, prepared.value.frames->scene(), prepared.value.frames->hudArt().sheets, options.width, options.height, clock, render::deterministicAa());
    recorder.setSceneParts(scene.parts, scene.minWeight);
    const auto output = gpu->createTexture(shotOutputDesc(options, "demo-draw output"));
    const auto fence = stream.value != nullptr ? recorder.record(*stream.value, *output, rhi::UseCopySrc) : recorder.recordBlank(*output, rhi::UseCopySrc);
    if (!fence.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str());
      return kExitError;
    }
    gpu->flush();
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
      return kExitError;
    }
    const view::ScreenFadeFact& fade = session.current().views[0].screenFade.fades[0];
    std::printf("%s on %s: demo tick %u, %ux%u, fade alpha %u (%u, %u, %u), cars %d, pixel hash %s%s\n", options.out.c_str(), gpu->adapterName().c_str(), options.field, options.width,
                options.height, static_cast<unsigned>(fade.alpha), static_cast<unsigned>(fade.colour[0]), static_cast<unsigned>(fade.colour[1]), static_cast<unsigned>(fade.colour[2]),
                static_cast<int>(session.current().views[0].carCount), core::toHex16(pixels.value).c_str(), stream.value == nullptr ? " (black: no camera)" : "");
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
