// The player's recorder swaps the HUD's sheets with a race whose differ (playtest 2 A; `live::RecorderSceneGpu`, `FrameRecorder::makeHudSheets` / `useHudSheets`), on a real device with the debug layer on: a frame
// whose 2D layer names a sheet only the next race has is refused while the first race's sheets are in place; a commit of a race with the same sheets keeps them (the layer is still refused); the commit of the
// race with one more sheet puts it in place, and the same layer is drawn. The scenes are of nothing (the menus' empty frames). Skipped (77) without an adapter.
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

#include "check.h"
#include "core/clock.h"
#include "host/live/dlss_addon.h"
#include "host/live/recorder_scene_gpu.h"
#include "host/menu_car_set.h"
#include "render/frontend/texture_id.h"
#include "rhi/error.h"
#include "render/post/anti_aliasing.h"
#include "rhi/gpu.h"
#include "rhi/test_hooks.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint32_t kSize = 64;

std::unique_ptr<host::FrameBuilder> emptyFrames() {
  render::Settings settings;
  settings.renderWidth = kSize;
  settings.renderHeight = kSize;
  auto made = host::makeEmptyMenuFrames(settings);
  CHECK(made.ok());
  return made.ok() ? std::move(made.value) : nullptr;
}

// A frame of nothing but one quad naming HUD sheet `sheet`.
render::CommandStream streamNaming(std::uint32_t sheet) {
  render::CommandStream stream;
  stream.frame.renderWidth = kSize;
  stream.frame.renderHeight = kSize;
  render::Quad2d quad;
  quad.width = 640;
  quad.height = 448;
  quad.colour = {1, 1, 1, 1};
  quad.texture = render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + sheet};
  stream.layer.quads.push_back(quad);
  return stream;
}

bool drawn(rhi::Device& device, render::FrameRecorder& recorder, rhi::Texture& target, const render::CommandStream& stream) {
  const auto fence = recorder.record(stream, target, rhi::UseCopySrc);
  device.flush();
  if (!fence.ok()) std::printf("  refused: %s\n", fence.error.c_str());
  return fence.ok();
}

// An upscaler to script the recorder's fallback: `prepares` sizes are served and then every prepare fails; `recordThrows` makes a record fail like a context that does not start.
class ScriptedUpscaler final : public rhi::TemporalUpscaler {
 public:
  ScriptedUpscaler(int prepares, bool recordThrows) : prepares_(prepares), recordThrows_(recordThrows) {}
  bool prepare(std::uint32_t, std::uint32_t, std::uint32_t, std::string& why) override {
    if (prepares_-- > 0) return true;
    why = "scripted: no more sizes";
    return false;
  }
  void release(std::uint32_t) override {}
  void setIdleSeconds(double) override {}
  std::size_t viewCount() const override { return 0; }
  std::size_t viewsWithContext() const override { return 0; }
  void record(rhi::CommandList&, std::uint32_t, const rhi::UpscaleInputs&) override {
    if (recordThrows_) rhi::fail(rhi::kLimitExceeded, "scripted: the context does not start", __FILE__, __LINE__);
  }

 private:
  int prepares_;
  bool recordThrows_;
};

// B1 (K9 AA1): a vendor resolve that cannot be had ends the recorder on the own TAA with the reason, and it keeps drawing: at construction, at a later resize, and at the first record.
void checkFallback(rhi::Device& device) {
  const core::CounterClock clock;
  auto frames = emptyFrames();
  if (!frames) return;
  const auto targetOf = [&](std::uint32_t size) {
    rhi::TextureDesc desc;
    desc.fmt = rhi::Format::RGBA8Unorm;
    desc.w = desc.h = size;
    desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
    desc.name = "fallback target";
    return device.createTexture(desc);
  };
  const std::shared_ptr<rhi::Texture> target = targetOf(kSize), bigTarget = targetOf(2 * kSize);
  render::CommandStream stream;   // a frame of nothing: no layer, so no sheet is named
  stream.frame.renderWidth = stream.frame.renderHeight = kSize;
  // 1. The upscaler refuses the first size.
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, std::make_unique<ScriptedUpscaler>(0, false));
  {
    render::FrameRecorder recorder(device, frames->scene(), frames->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Fsr);
    CHECK(recorder.antiAliasing() == render::AntiAliasing::Taa && recorder.antiAliasingNote().find("scripted") != std::string::npos);
    CHECK(drawn(device, recorder, *target, stream));
  }
  // 2. The first size is served and the one after a resize is not: the recorder is on the FSR path, then falls back at the resize and draws at the new size.
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, std::make_unique<ScriptedUpscaler>(1, false));
  {
    render::FrameRecorder recorder(device, frames->scene(), frames->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Fsr);
    CHECK(recorder.antiAliasing() == render::AntiAliasing::Fsr && recorder.antiAliasingNote().empty());
    recorder.resize(2 * kSize, 2 * kSize);
    CHECK(recorder.antiAliasing() == render::AntiAliasing::Taa && recorder.antiAliasingNote().find("scripted") != std::string::npos);
    render::CommandStream big;
    big.frame.renderWidth = big.frame.renderHeight = 2 * kSize;
    CHECK(drawn(device, recorder, *bigTarget, big));
  }
  // 3. The upscaler is served but its first record fails (a context that does not start): that frame draws nothing of the scene, the recorder is on the TAA after it and keeps drawing.
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, std::make_unique<ScriptedUpscaler>(8, true));
  {
    render::FrameRecorder recorder(device, frames->scene(), frames->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Fsr);
    CHECK(recorder.antiAliasing() == render::AntiAliasing::Fsr);
    CHECK(drawn(device, recorder, *target, stream));
    CHECK(recorder.antiAliasing() == render::AntiAliasing::Taa && recorder.antiAliasingNote().find("does not start") != std::string::npos);
    CHECK(drawn(device, recorder, *target, stream) && drawn(device, recorder, *target, stream));
  }
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, nullptr);   // the device's own again is made at the next request
}

// The warm-up rule (K9 gate fix): a recorder whose scene is in place and whose view lost its context to the idle release (another view recorded for longer than the idle time) gets it back from the explicit warm of the
// recorder that is shown (`warmIfCold`), so that the scene's own picture finds it there; and a recorder that is only given foreign pictures (the sink's `noteForeignPicture` for the recorders not shown) is never warmed by
// them, however many idle cycles pass. On the device's real FSR (no NVIDIA file needed); skipped where FSR cannot start.
void checkWarmOfTheShownRecorder(rhi::Device& device) {
  const core::CounterClock clock;
  auto frames = emptyFrames();
  if (!frames) return;
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, nullptr);   // the device's own
  std::string why;
  rhi::TemporalUpscaler* up = device.upscaler(rhi::UpscalerKind::Fsr, why);
  if (up == nullptr) return;
  up->setIdleSeconds(0.2);
  {   // the recorders end before the upscaler they name is replaced (their passes give their views back to it)
    render::FrameRecorder a(device, frames->scene(), frames->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Fsr);
    render::FrameRecorder b(device, frames->scene(), frames->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Fsr);
    if (a.antiAliasing() != render::AntiAliasing::Fsr || b.antiAliasing() != render::AntiAliasing::Fsr) return;
    const std::size_t base = up->viewsWithContext();
    render::StagedScene sa(device, frames->scene());
    a.replaceScene(sa);   // a scene put in place warms its context
    device.flush();
    CHECK(up->viewsWithContext() == base + 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    render::StagedScene sb(device, frames->scene());
    b.replaceScene(sb);   // b's warm-up records after a's idle time: a's context is given back
    device.flush();
    CHECK(up->viewsWithContext() == base + 1);   // b's alone
    // (ii) a is parked: foreign pictures for it and b's own pictures over several idle cycles never bring its context back.
    for (int cycle = 0; cycle < 4; ++cycle) {
      a.noteForeignPicture();
      b.warmIfCold();
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
      a.noteForeignPicture();
      device.flush();
      CHECK(up->viewsWithContext() == base + 1);
    }
    // (i) a is shown again and draws no scene this picture: its explicit warm brings the context back before any picture of its scene.
    up->setIdleSeconds(10.0);   // (b is idle too by now and a's warm-up would give its context back: the rule is shown on a alone)
    a.warmIfCold();
    device.flush();
    CHECK(up->viewsWithContext() == base + 2);
    a.warmIfCold();   // nothing more to make
    CHECK(up->viewsWithContext() == base + 2);
    up->setIdleSeconds(1.0);
  }
  rhi::installUpscalerForTest(device, rhi::UpscalerKind::Fsr, nullptr);
}

bool anyByte(const std::vector<std::uint8_t>& bytes) {
  for (const std::uint8_t b : bytes)
    if (b != 0) return true;
  return false;
}

// D (memory audit 2026-12-10, `render::FrameTargetPool`): two recorders of one pool and one size draw into one part (the HUD target the first drew is the second's), a recorder of another size or of no pool has
// its own, and a recorder made after both is given the same part.
render::CommandStream whiteQuad() {
  render::CommandStream stream = streamNaming(0);
  stream.layer.quads[0].texture = render::kNoTexture;   // (untextured: the empty frames hold no sheet)
  return stream;
}

void checkSharedTargets(rhi::Device& device) {
  const core::CounterClock clock;
  auto frames = emptyFrames();
  if (!frames) return;
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = desc.h = kSize;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.name = "shared targets' output";
  const std::shared_ptr<rhi::Texture> target = device.createTexture(desc);
  const auto pool = render::makeFrameTargetPool();
  const auto make = [&](std::uint32_t size, std::shared_ptr<render::FrameTargetPool> with) {
    return std::make_unique<render::FrameRecorder>(device, frames->scene(), frames->hudArt().sheets, size, size, clock, render::AntiAliasing::Taa, 2u, std::move(with));
  };
  auto a = make(kSize, pool), b = make(kSize, pool), own = make(kSize, nullptr), big = make(2 * kSize, pool);
  CHECK(drawn(device, *a, *target, whiteQuad()));
  const render::PictureInputs drawnByA = a->readInputs();
  CHECK(anyByte(drawnByA.hud));
  CHECK(b->readInputs().hud == drawnByA.hud);   // one part
  CHECK(!anyByte(own->readInputs().hud));        // its own part, never drawn
  const render::PictureInputs other = big->readInputs();
  CHECK(other.width == 2 * kSize && !anyByte(other.hud));   // another size: another part
  auto later = make(kSize, pool);
  CHECK(later->readInputs().hud == drawnByA.hud);   // made after: the pool's part, none of its own
  own->shareTargets(pool);                          // a recorder that has drawn nothing joins the pool
  CHECK(own->readInputs().hud == drawnByA.hud);
  // The second draws a frame of nothing: the part changes hands, so the HUD target is cleared (not taken as already blank: `hudBlank` is the last drawer's).
  render::CommandStream nothing;
  nothing.frame.renderWidth = nothing.frame.renderHeight = kSize;
  CHECK(drawn(device, *a, *target, nothing));   // A's empty layer: its target blank, A's `hudBlank` set
  CHECK(drawn(device, *b, *target, whiteQuad()));
  CHECK(drawn(device, *a, *target, nothing));   // back to A: a blank layer over B's quad must still be drawn
  CHECK(!anyByte(a->readInputs().hud));
}

void run(rhi::Device& device) {
  checkSharedTargets(device);
  checkFallback(device);
  checkWarmOfTheShownRecorder(device);
  CHECK(!host::dlss::streamlineLoaded());   // a TAA recorder, a FSR one and the fallbacks above: no NVIDIA DLL was ever loaded
  const core::CounterClock clock;
  auto first = emptyFrames(), same = emptyFrames(), next = emptyFrames();
  if (!first || !same || !next) return;
  // The next race's art: one sheet more (another course's map)
  assets::HudSheet extra;
  extra.width = extra.height = 1;
  extra.rgba = {255, 0, 0, 255};
  const_cast<assets::HudArt&>(next->hudArt()).sheets.push_back(extra);
  const std::uint32_t added = static_cast<std::uint32_t>(first->hudArt().sheets.size());   // the index only the next race has

  render::FrameRecorder recorder(device, first->scene(), first->hudArt().sheets, kSize, kSize, clock, render::deterministicAa());
  CHECK(recorder.antiAliasing() == render::AntiAliasing::Taa);
  {   // a vendor mode asked for while no upscaler is built (K9 AA0): the recorder resolves with the own TAA and says so
    render::FrameRecorder asked(device, first->scene(), first->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Dlaa);
    CHECK(asked.antiAliasing() == render::AntiAliasing::Taa);
  }
  host::live::RecorderSceneGpu gpu(device, recorder, &first->hudArt(), nullptr);   // (no texture compression)
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = desc.h = kSize;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.name = "hud swap target";
  const std::shared_ptr<rhi::Texture> target = device.createTexture(desc);
  const render::CommandStream naming = streamNaming(added);

  CHECK(!drawn(device, recorder, *target, naming));   // the first race's sheets: no such sheet
  auto keep = gpu.prepare(*same);
  gpu.commit(*keep);
  CHECK(!drawn(device, recorder, *target, naming));   // the same sheets: nothing swapped
  auto swap = gpu.prepare(*next);
  gpu.commit(*swap);
  CHECK(drawn(device, recorder, *target, naming));    // the next race's sheets are in place
  CHECK(drawn(device, recorder, *target, streamNaming(0)));
  // The scene retired before the next is staged (docs/status/k8/memory.md P6: a scene of nothing in place, under the debug layer), then the next one committed: the HUD's sheets stay (they are the race's,
  // not the scene's) and the recorder draws again.
  const auto dropBegin = std::chrono::steady_clock::now();
  gpu.retire();
  std::printf("dropScene: %.3f ms on the drawing thread (the debug layer on)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - dropBegin).count());
  const auto secondBegin = std::chrono::steady_clock::now();
  gpu.retire();   // a second drop in a row (the scene of nothing replaced by another): as cheap
  std::printf("dropScene again: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - secondBegin).count());
  auto after = gpu.prepare(*next);
  gpu.commit(*after);
  CHECK(drawn(device, recorder, *target, naming));
}

}  // namespace

int main() {
  rhi::DeviceOptions options;
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    std::printf("no device: %s\n", e.what());
    return e.code == rhi::kUnsupportedAdapter ? 77 : 1;
  }
  try {
    run(*device);
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
  }
  std::printf("host_recorder_hud_swap: %s on %s\n", g_failures == 0 ? "passed" : "FAILED", device->adapterName().c_str());
  return g_failures == 0 ? 0 : 1;
}
