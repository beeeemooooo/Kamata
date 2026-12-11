#include "host/apply_settings.h"
#include "host/live/menu_shot_rig.h"

#include <vector>

#include "core/png_writer.h"
#include "core/hash.h"
#include "host/picture_series.h"
#include "render/execute/readback.h"
#include "render/menu/menu_layer.h"

namespace kamata::host::live {

core::Outcome<std::unique_ptr<MenuShotRig>> MenuShotRig::make(const RaceOptions& options, MenuData& data, bool waitForSets, bool warm) {
  using Result = core::Outcome<std::unique_ptr<MenuShotRig>>;
  auto device = makeDevice(options);
  if (!device.ok()) return Result::failure(device.error);
  std::unique_ptr<MenuShotRig> rig(new MenuShotRig);
  rig->device = std::move(device.value);
  rig->flush.emplace(*rig->device);   // first: a failure below releases the recorder and the painter after the GPU is idle
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = options.width;
  desc.h = options.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.clear.colour[3] = 1.0f;
  desc.name = "menus shot target";
  rig->target = rig->device->createTexture(desc);
  rig->recorder.emplace(*rig->device, data.art.sheets, 1);
  auto painter = MenuScenePainter::make(*rig->device, data, *rig->recorder, rig->clock, options.threads, carriedAntiAliasing(options), waitForSets, warm ? options.width : 0, warm ? options.height : 0);
  if (!painter.ok()) return Result::failure(painter.error);
  rig->painter = std::move(painter.value);
  rig->painter->setTextureFiltering(options.textureFiltering);   // (off unless --texture-filtering on: the pins and shots are of the game's look)
  rig->textureEncoder = textureEncoderFor(options.textureCompression, options.adapter);
  rig->painter->setTextureCompression(options.textureCompression, rig->textureEncoder.get());   // (off unless --texture-compression on, the same way)
  if (options.sceneParts) rig->painter->setSceneParts(*options.sceneParts, options.sceneMinWeight);   // (a shot is one list unless asked: the check that parts draw the same menus)
  return Result::success(std::move(rig));
}

std::string MenuShotRig::seriesPath(const std::string& out, const std::string& name) { return host::seriesPath(out, name); }

core::Outcome<MenuShotRig::Shot> MenuShotRig::shoot(const MenuScenePicture& picture, const std::string& path) {
  using Result = core::Outcome<Shot>;
  const std::uint32_t width = target->width(), height = target->height();
  Shot shot;
  shot.built = picture.layers->build(*picture.frame, render::menu::menuLayerWidth(width, height));
  const auto fence = painter->draw(picture, shot.built, *target, rhi::UseCopySrc);
  if (!fence.ok()) return Result::failure(fence.error);
  device->flush();
  const std::vector<std::uint8_t> image = render::readTexture(*device, *target);
  if (const core::Status written = core::writePng(path, width, height, image); !written.ok()) return Result::failure(written.error);
  shot.hash = core::fnv1a64(image.data(), image.size());
  return Result::success(std::move(shot));
}

}  // namespace kamata::host::live
