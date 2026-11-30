#include "commands/logo_draw_command.h"

#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "host/flow_lead.h"
#include "load/disc_game.h"
#include "render/logo_pass/logo_art.h"
#include "render/logo_pass/logo_recorder.h"
#include "rhi/error.h"
#include "view/logo_frame.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool logo-draw <disc: CHD or folder> --field N --out <file.png> [--from F] [--size WxH] [--adapter name] [--no-debug]\n";

// The oracle's field of the logo screen's tick n (docs/behaviour/logo-screen.md 8): the screen's own tick 0 is the attract loop's tick 27, and a tick's picture is shown on the field three later.
constexpr std::uint32_t kFirstField = 30;

}  // namespace

int runLogoDraw(std::span<const std::string_view> args) {
  ShotOptions options;
  if (!parseShotOptions(args, options) || options.field < kFirstField) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = load::DiscGame::open(std::filesystem::path(options.disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  auto logoData = game.value->logoData();
  auto titleData = game.value->titleData();
  if (!logoData.ok() || !titleData.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", (!logoData.ok() ? logoData.error : titleData.error).c_str());
    return kExitError;
  }
  const auto art = render::LogoArt::make(logoData.value.file, logoData.value.sceneWords);
  if (!art.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", art.error.c_str());
    return kExitError;
  }
  // The screens are the flow's own, built and run as the windowed run builds and runs them (host/live/live_run.cpp): the logo's first tick is the field `kFirstField`, and the machine's logo mode ends on its last.
  host::FlowLead flow({.logoData = logoData.value, .titleWords = titleData.value.words});
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::Backend::D3D12, device);
    render::LogoRecorder recorder(*gpu, *art.value, 1);   // the recorder the windowed run draws the logo with
    const auto output = gpu->createTexture(shotOutputDesc(options, "logo-draw output"));
    std::uint64_t hash = 0;
    for (std::uint32_t field = kFirstField; field <= options.field; ++field) {
      flow.lead.step(std::nullopt);   // the screen is stepped from its first tick: its state is the fields before
      if (field < options.from) continue;
      const std::optional<host::ScreenPicture> picture = flow.lead.picture();
      const view::LogoFrame* const* shown = picture.has_value() ? std::get_if<const view::LogoFrame*>(&*picture) : nullptr;
      const view::LogoFrame* frame = shown != nullptr ? *shown : nullptr;
      if (frame == nullptr) {
        std::fprintf(stderr, "kamatatool: field %u: the flow has left the logo\n", field);
        return kExitError;
      }
      const auto draw = art.value->draw(*frame);
      if (!draw.ok()) {
        std::fprintf(stderr, "kamatatool: field %u: %s\n", field, draw.error.c_str());
        return kExitError;
      }
      hash = render::hashLogoDraw(draw.value);
      std::printf("field %u: %zu triangles, %zu sprites, %zu points, shade %g, feedback %u\n", field, draw.value.triangles.size(), draw.value.sprites.size(), draw.value.points.size(), static_cast<double>(draw.value.shade), draw.value.feedbackAlpha);
      const auto fence = recorder.drawField(*frame, *output, rhi::UseCopySrc);
      if (!fence.ok()) {
        std::fprintf(stderr, "kamatatool: field %u: %s\n", field, fence.error.c_str());
        return kExitError;
      }
      gpu->flush();
    }
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
      return kExitError;
    }
    std::printf("%s on %s: field %u, %ux%u, draw hash %s, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.field, options.width, options.height, core::toHex16(hash).c_str(),
                core::toHex16(pixels.value).c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
