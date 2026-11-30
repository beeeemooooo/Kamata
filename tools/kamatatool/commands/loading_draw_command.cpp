#include "commands/loading_draw_command.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "host/demo_plan.h"
#include "host/loading_constants.h"
#include "ui/loading/loading_screen.h"
#include "load/disc_game.h"
#include "render/frontend/loading_pictures.h"
#include "render/screen_pass/screen_recorder.h"
#include "rhi/error.h"
#include "view/loading_frame.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool loading-draw <disc: CHD or folder> --counter N --out <file.png> [--size WxH] [--adapter name] [--no-debug]\n";

}  // namespace

int runLoadingDraw(std::span<const std::string_view> args) {
  ShotOptions options;
  if (!parseShotOptions(args, options, "--counter") || options.field < 1 || options.from != options.field) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = load::DiscGame::open(std::filesystem::path(options.disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const auto art = game.value->loadingData();
  if (!art.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", art.error.c_str());
    return kExitError;
  }
  const std::unique_ptr<const render::LoadingPictures> pictures = render::LoadingPictures::make(art.value);
  const auto ramps = game.value->demoRamps();
  if (!ramps.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", ramps.error.c_str());
    return kExitError;
  }
  const auto demoCars = game.value->demoCars();
  if (!demoCars.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", demoCars.error.c_str());
    return kExitError;
  }
  // The screen is the ui's (`ui::LoadingScreen`) with the first demo's wait, stepped from its first tick with no Start; it has no history, so only the counter asked for is drawn.
  ui::LoadingScreen screen(host::loadingConstantsOf(art.value.words), host::DemoPlanner(ramps.value, demoCars.value).next().wait);
  view::LoadingFrame frame;
  for (std::uint32_t counter = 1; counter <= options.field; ++counter) {
    frame = screen.step(false);
    if (frame.done() && counter != options.field) {
      std::fprintf(stderr, "kamatatool: counter %u: the loading screen has ended\n", counter);
      return kExitError;
    }
  }
  const auto draw = pictures->draw(frame);
  if (!draw.ok()) {
    std::fprintf(stderr, "kamatatool: counter %u: %s\n", options.field, draw.error.c_str());
    return kExitError;
  }
  std::printf("counter %u: %zu layers, %zu primitives\n", options.field, frame.layers.size(), draw.value.quads.size());
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::Backend::D3D12, device);
    render::ScreenRecorder recorder(*gpu, pictures->images(), 1);   // the recorder the windowed run draws the loading screen with
    const auto output = gpu->createTexture(shotOutputDesc(options, "loading-draw output"));
    const auto fence = recorder.draw(draw.value, *output, rhi::UseCopySrc);
    if (!fence.ok()) {
      std::fprintf(stderr, "kamatatool: counter %u: %s\n", options.field, fence.error.c_str());
      return kExitError;
    }
    gpu->flush();
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
      return kExitError;
    }
    std::printf("%s on %s: counter %u, %ux%u, draw hash %s, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.field, options.width, options.height,
                core::toHex16(render::hashScreenDraw(draw.value)).c_str(), core::toHex16(pixels.value).c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
