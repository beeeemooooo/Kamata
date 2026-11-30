#include "commands/title_draw_command.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "host/title_constants.h"
#include "host/title_flow_screen.h"
#include "load/disc_game.h"
#include "render/frontend/screen_fill.h"
#include "render/frontend/title_pictures.h"
#include "render/screen_pass/screen_recorder.h"
#include "rhi/error.h"
#include "view/title_frame.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool title-draw <disc: CHD or folder> --field N --out <file.png> [--size WxH] [--adapter name] [--no-debug] [--fill]\n";

// The oracle's field of the title screen's tick n: the screen's first tick is the attract loop's record 3517 (docs/behaviour/title-screen.md 1), and the oracle's frame of a field shows the record of the
// same number (observed on the frames 3630, 3900 and 4440: the grid's place and the leaving fade's level match at this offset and at no other within three ticks; docs/behaviour/render-title.md 4).
constexpr std::uint32_t kFirstField = 3517;

}  // namespace

int runTitleDraw(std::span<const std::string_view> allArgs) {
  // `--fill`: the band between the title's bars fills a wide picture, as in the window (host::live::ScreenPictures).
  std::vector<std::string_view> args;
  bool fill = false;
  for (const std::string_view a : allArgs) {
    if (a == "--fill") fill = true;
    else args.push_back(a);
  }
  ShotOptions options;
  if (!parseShotOptions(args, options) || options.field < kFirstField || options.from != options.field) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = load::DiscGame::open(std::filesystem::path(options.disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const auto data = game.value->titleData();
  if (!data.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", data.error.c_str());
    return kExitError;
  }
  const auto pictures = render::TitlePictures::make(data.value.art);
  if (!pictures.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", pictures.error.c_str());
    return kExitError;
  }
  // The screen is the flow's own (host/title_flow_screen.h), stepped from its first tick with no Start; the title has no history, so only the field asked for is drawn.
  host::TitleFlowScreen screen(host::titleConstantsOf(data.value.words));
  core::LibraryRandomStream random{0};
  flow::ScreenContext context{random};
  for (std::uint32_t field = kFirstField; field <= options.field; ++field) {
    if (screen.step({false}, context) == flow::ScreenStatus::Done && field != options.field) {
      std::fprintf(stderr, "kamatatool: field %u: the title has ended\n", field);
      return kExitError;
    }
  }
  const view::TitleFrame& frame = screen.frame();
  const auto draw = pictures.value->draw(frame);
  if (!draw.ok()) {
    std::fprintf(stderr, "kamatatool: field %u: %s\n", options.field, draw.error.c_str());
    return kExitError;
  }
  std::printf("field %u: counter %u, grid phase %u, scroll %d, shift %u, %zu sprites, fill %u, fade %u, %zu primitives\n", options.field, frame.counter, frame.gridPhase, frame.gridScroll, frame.gridShift,
              frame.sprites.size(), frame.clearAlpha, frame.fading ? frame.fadeAlpha : 0u, draw.value.quads.size());
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::Backend::D3D12, device);
    render::ScreenRecorder recorder(*gpu, pictures.value->images(), 1);   // the recorder the windowed run draws the title with
    const auto output = gpu->createTexture(shotOutputDesc(options, "title-draw output"));
    const render::ScreenFill screenFill = fill ? render::letterboxFillOf(options.width, options.height, view::kTitleBars[0].solidLine, view::kTitleBars[1].solidLine) : render::ScreenFill{};
    const auto fence = recorder.draw(draw.value, *output, rhi::UseCopySrc, screenFill);
    if (!fence.ok()) {
      std::fprintf(stderr, "kamatatool: field %u: %s\n", options.field, fence.error.c_str());
      return kExitError;
    }
    gpu->flush();
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
      return kExitError;
    }
    std::printf("%s on %s: field %u, %ux%u, draw hash %s, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.field, options.width, options.height,
                core::toHex16(render::hashScreenDraw(draw.value)).c_str(), core::toHex16(pixels.value).c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
