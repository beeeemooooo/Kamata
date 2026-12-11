// The Metal swap chain (rhi/metal/metal_swapchain.mm), on a CAMetalLayer that no window carries (a layer with no window is never composed: the system shows nothing of what is presented to it): the
// buffers, the pointer rule, a frame drawn, read back and presented in each mode, the refusals, a resize, the frame wait, and the display timing on the steady clock. Exit codes as the other GPU tests: 77
// nothing could run. The Metal API validation is the environment's (MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1; the gate runs this under it too).
//
// What this does not prove: that a picture reaches a screen, how the present modes pace, or what a window the compositor shows reports as its drawables' presented times: the windowed run is
// `kamata --hidden` and the visible one (docs/status/k13/phase1.md, slice 12). A layer with no window gives drawables whose presented time is 0 (observed), so every present after the first is told
// Occluded, which is what the test checks of the status.
#import <Foundation/Foundation.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "rhi/error.h"
#include "rhi/gpu.h"
#include "rhi/metal/metal_spacings.h"
#include "rhi/metal/metal_test_hooks.h"
#include "rhi/present/swapchain.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

namespace {

using namespace kamata::rhi;

constexpr int kSkip = 77;

bool closeTo(uint8_t got, float want) { return std::abs(int(got) - int(want * 255.0f + 0.5f)) <= 1; }

int64_t steadyNowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

CAMetalLayer* bareLayer() {
  CAMetalLayer* layer = [CAMetalLayer layer];
  layer.drawableSize = CGSizeMake(64, 48);
  return layer;
}

// One frame: clear to `colour`, copy the picture out, submit, then present in `mode`. The pixel (0, 0) read back is returned in `pixel`.
PresentStatus frame(Device& device, Swapchain& chain, PresentMode mode, const float colour[4], uint8_t pixel[4]) {
  CHECK(chain.waitForFrame(5000));
  Texture* buffer = chain.backBuffer();
  const SubresourceLayout layout = device.copyLayout(Format::RGBA8Unorm, buffer->width(), buffer->height(), 0);
  BufferDesc bd;
  bd.bytes = layout.offset + layout.bytes;
  bd.mem = Memory::Readback;
  const std::shared_ptr<Buffer> readback = device.createBuffer(bd);
  CommandList* cl = device.begin();
  cl->use(buffer, UseRenderTarget);
  cl->clearColor(buffer, colour);
  cl->use(buffer, UseCopySrc);
  cl->copyTextureToBuffer(readback.get(), layout, buffer);
  cl->use(buffer, UsePresent);
  device.wait(device.submit(cl));
  std::memcpy(pixel, readback->mapped() + layout.offset, 4);
  return chain.present(mode);
}

template <class F>
bool refusedWith(F&& f, long code) {
  try {
    f();
  } catch (const Error& e) {
    return e.code == code;
  }
  return false;
}

void checkRefusals(Device& device, CAMetalLayer* layer) {
  SwapchainDesc d;
  d.nativeWindow = nullptr;
  CHECK(refusedWith([&] { Swapchain::create(device, d); }, kLimitExceeded));  // no layer
  NSObject* notALayer = [[NSObject alloc] init];
  d.nativeWindow = (__bridge void*)notALayer;
  CHECK(refusedWith([&] { Swapchain::create(device, d); }, kLimitExceeded));  // not a CAMetalLayer
  d.nativeWindow = (__bridge void*)layer;
  d.bufferCount = 1;
  CHECK(refusedWith([&] { Swapchain::create(device, d); }, kLimitExceeded));  // two buffers at least
  d.bufferCount = 3;
  d.maxLatency = 4;
  CHECK(refusedWith([&] { Swapchain::create(device, d); }, kLimitExceeded));  // more frames in flight than buffers
}

// The pointer rule of swapchain.h: a pointer stays the same within a frame, differs from its neighbours' (one wrapper per slot), comes round after `count` presents, and stays valid until resize.
void checkPointerRule(Device& device, Swapchain& chain, uint32_t count) {
  std::vector<Texture*> seen;
  for (uint32_t i = 0; i < count * 2; ++i) {
    CHECK(chain.waitForFrame(5000));
    Texture* first = chain.backBuffer();
    CHECK(chain.backBuffer() == first);  // the same within the frame, asked twice
    seen.push_back(first);
    const float colour[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    CommandList* cl = device.begin();
    cl->use(first, UseRenderTarget);
    cl->clearColor(first, colour);
    cl->use(first, UsePresent);
    device.submit(cl);
    chain.present(PresentMode::NoSync);
  }
  const std::set<Texture*> distinct(seen.begin(), seen.end());
  CHECK(distinct.size() == count);
  for (uint32_t i = 0; i + count < seen.size(); ++i) CHECK(seen[i] == seen[i + count]);
  for (Texture* t : seen) CHECK(t->width() == chain.width() && t->height() == chain.height() && t->desc().fmt == Format::RGBA8Unorm);  // all still valid
  device.wait(device.mark());
}

void checkPresentModes(Device& device, Swapchain& chain) {
  const PresentMode modes[] = {PresentMode::Sync, PresentMode::NoSync, PresentMode::Sync, PresentMode::NoSync};
  int i = 0, occluded = 0;
  for (const PresentMode mode : modes) {
    const float colour[4] = {0.25f, 0.5f, float(i % 4) * 0.25f, 1.0f};
    uint8_t pixel[4] = {};
    if (frame(device, chain, mode, colour, pixel) == PresentStatus::Occluded) ++occluded;
    CHECK(closeTo(pixel[0], colour[0]) && closeTo(pixel[1], colour[1]) && closeTo(pixel[2], colour[2]) && pixel[3] == 255);
    ++i;
  }
  std::printf("    presents to a layer with no window: %d of %d reported Occluded\n", occluded, i);
  CHECK(!chain.tearingAvailable());
  CHECK(refusedWith([&] { chain.present(PresentMode::Tearing); }, kLimitExceeded));  // no tearing flag on macOS
}

// The frame wait: each present gives its permit back (the drawable's presented handler runs, shown or not), so a long run of frames never runs dry, and a wait of no time is answered, not hung.
void checkFrameWait(Device& device, Swapchain& chain) {
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 60; ++i) {
    CHECK(chain.waitForFrame(5000));
    CHECK(chain.waitForFrame(0));  // already holding the frame's permit: true, and no second permit is taken
    const float colour[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    CommandList* cl = device.begin();
    cl->use(chain.backBuffer(), UseRenderTarget);
    cl->clearColor(chain.backBuffer(), colour);
    cl->use(chain.backBuffer(), UsePresent);
    device.submit(cl);
    chain.present(PresentMode::NoSync);
  }
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("    60 frames through the permits (maxLatency 1): %.1f ms\n", ms);
  CHECK(ms < 5000.0);
  device.wait(device.mark());
}

// The permit comes back when the GPU has finished the frame, not when the picture is on the glass (review of PR #626, B2). A layer with no window reports a picture as dropped as soon as the GPU has done with it, which
// is the same moment, so the test makes the system late: the drawable's presented handlers do their work 40 ms after the system called them (metal_test_hooks.h), as the compositor's would for a picture it holds a refresh
// or more. With maxLatency 1, `waitForFrame(0)` answers whether the permit is back at that moment (it takes no drawable until it has the permit), and it is polled every 100 us from the present: true within a few
// milliseconds when the permit is the completed handler's, true at 40 ms or later when it is the presented handler's (the mutation this test is for). The picture's shown time is unknown right after its present
// (Pending: the handler has not run; the spare texture's path, which gives its permit by construction, says "not shown" at once), so the drawable's path is the one under test. Only a chain's first presents are on it (three
// the system did not show in a row make the swap chain draw into a texture of its own), so each chain, on a fresh layer, gives two samples.
void checkPermitIsGpuDone(Device& device, const SwapchainDesc& base) {
  constexpr double kLateMs = 20.0;
  kamata::rhi::metal::holdPresentedHandlersForTest(device, 40);
  int samples = 0, late = 0;
  double slowest = 0.0;
  for (int chainNumber = 0; chainNumber < 10; ++chainNumber) {
    @autoreleasepool {
      CAMetalLayer* layer = bareLayer();
      SwapchainDesc desc = base;
      desc.nativeWindow = (__bridge void*)layer;
      desc.maxLatency = 1;
      std::unique_ptr<Swapchain> chain = Swapchain::create(device, desc);
      CHECK(chain->waitForFrame(5000));
      for (uint64_t picture = 1; picture <= 2; ++picture) {
        const float colour[4] = {0.0f, 0.0f, 1.0f, 1.0f};
        CommandList* cl = device.begin();
        cl->use(chain->backBuffer(), UseRenderTarget);
        cl->clearColor(chain->backBuffer(), colour);
        cl->use(chain->backBuffer(), UsePresent);
        device.submit(cl);
        const PresentPlan plan{picture, 0};
        const auto presented = std::chrono::steady_clock::now();
        chain->present(PresentMode::Sync, &plan);
        CHECK(chain->shownAt(picture).state == PictureShown::State::Pending);  // a drawable was presented, and the system has not said what it did with it
        auto askedAt = std::chrono::steady_clock::now();
        while (!chain->waitForFrame(0) && std::chrono::steady_clock::now() - presented < std::chrono::milliseconds(500)) {
          [NSThread sleepForTimeInterval:0.0001];
          askedAt = std::chrono::steady_clock::now();
        }
        const double ms = std::chrono::duration<double, std::milli>(askedAt - presented).count();  // when the successful (or last) ask began
        ++samples;
        late += ms > kLateMs ? 1 : 0;
        slowest = std::max(slowest, ms);
      }
      device.wait(device.mark());
    }
  }
  kamata::rhi::metal::holdPresentedHandlersForTest(device, 0);
  std::printf("    permit back after a present of a drawable whose presented handler is 40 ms late: %d of %d samples later than %.0f ms (slowest %.2f ms)\n", late, samples, kLateMs, slowest);
  CHECK(late == 0);
}

// present(mode, plan) and shownAt: a picture's number answers Pending until the system has said, then NotShown (a layer with no window shows nothing) or a time; a number never presented is Pending.
void checkShownTimes(Device& device, Swapchain& chain) {
  CHECK(chain.shownAt(123456).state == PictureShown::State::Pending);
  CHECK(chain.waitForFrame(5000));
  const float colour[4] = {1.0f, 1.0f, 0.0f, 1.0f};
  CommandList* cl = device.begin();
  cl->use(chain.backBuffer(), UseRenderTarget);
  cl->clearColor(chain.backBuffer(), colour);
  cl->use(chain.backBuffer(), UsePresent);
  device.submit(cl);
  const PresentPlan plan{777, steadyNowNs() + 20'000'000};
  chain.present(PresentMode::Sync, &plan);
  PictureShown said;
  for (int i = 0; i < 200 && (said = chain.shownAt(777)).state == PictureShown::State::Pending; ++i) [NSThread sleepForTimeInterval:0.005];
  std::printf("    shown time of a picture on a layer with no window: state %d, %lld\n", int(said.state), static_cast<long long>(said.ns));
  CHECK(said.state == PictureShown::State::NotShown || (said.state == PictureShown::State::Shown && said.ns > 0));
}

// The spacings the NoSync present waits by (review item 3): the shortest of the recent ones, a stall's one long spacing is no new rate, two in a row at another rate are, and clear() forgets all.
void checkSpacings() {
  kamata::rhi::metal::Spacings s;
  CHECK(s.empty() && s.shortest() == 0);
  for (int i = 0; i < 20; ++i) s.add(8'333'333);
  CHECK(s.shortest() == 8'333'333);
  s.add(50'000'000);  // a stall
  s.add(8'333'333);
  CHECK(s.shortest() == 8'333'333);
  s.add(4'000'000);  // one short spacing (a re-anchor one slot early) must not lower the wait: a faster rate needs two in a row too
  CHECK(s.shortest() == 8'333'333);
  s.add(8'333'333);
  CHECK(s.shortest() == 8'333'333);
  s.add(16'666'667);  // a step to 60 pictures a second ...
  CHECK(s.shortest() == 8'333'333);
  s.add(16'666'667);  // ... confirmed by the second
  CHECK(s.shortest() == 16'666'667);
  for (int i = 0; i < 20; ++i) s.add(16'666'000);
  CHECK(s.shortest() == 16'666'000);
  s.add(8'333'333);  // a step back up
  s.add(8'333'000);
  CHECK(s.shortest() == 8'333'000);
  s.clear();
  CHECK(s.empty());
}

void checkResize(Device& device, Swapchain& chain) {
  chain.resize(32, 24);
  CHECK(chain.width() == 32 && chain.height() == 24);
  CHECK(chain.waitForFrame(5000));
  CHECK(chain.backBuffer()->width() == 32 && chain.backBuffer()->height() == 24);
  const float colour[4] = {1.0f, 0.0f, 0.5f, 1.0f};
  chain.present(PresentMode::NoSync);  // the frame waited for, dropped unrendered
  uint8_t pixel[4] = {};
  frame(device, chain, PresentMode::NoSync, colour, pixel);
  CHECK(closeTo(pixel[0], 1.0f) && closeTo(pixel[1], 0.0f) && closeTo(pixel[2], 0.5f));
  CHECK(refusedWith([&] { chain.resize(0, 10); }, kLimitExceeded));
}

// The display timing, on the steady clock: libc++'s steady_clock is the one the swap chain reports on (CLOCK_MONOTONIC_RAW on macOS, which counts the machine's sleep, unlike CACurrentMediaTime), its
// refresh is within a few periods of now (on either side), its period is a real one, the grid gives the first refresh after now less than a period away, and two reads agree on the grid.
void checkDisplayTiming(Swapchain& chain) {
  const int64_t raw = int64_t(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW));
  CHECK(std::abs(raw - steadyNowNs()) < 1000000);  // std::chrono::steady_clock is CLOCK_MONOTONIC_RAW here
  const DisplayTiming a = chain.displayTiming();
  if (!a.valid) {
    std::printf("    display timing: not available\n");
    CHECK(false);
    return;
  }
  const int64_t now = steadyNowNs();
  std::printf("    display: period %.3f ms (%.1f Hz), a refresh %.2f ms from now\n", double(a.refreshPeriodNs) / 1e6, 1e9 / double(a.refreshPeriodNs), double(a.refreshNs - now) / 1e6);
  CHECK(a.refreshPeriodNs > 1000000 && a.refreshPeriodNs < 200000000);
  const int64_t offset = a.refreshNs - now;
  CHECK(offset < 4 * a.refreshPeriodNs && -offset < 4 * a.refreshPeriodNs);
  const int64_t next = a.nextRefreshAfter(now);
  CHECK(next > now && next - now <= a.refreshPeriodNs);
  // Monotonic: later reads never name an earlier refresh, and every refresh is on the first read's grid to within a millisecond of the display link's jitter.
  int64_t last = a.refreshNs;
  for (int i = 0; i < 20; ++i) {
    [NSThread sleepForTimeInterval:0.011];
    const DisplayTiming b = chain.displayTiming();
    CHECK(b.valid && b.refreshNs >= last);
    last = b.refreshNs;
    const int64_t grid = (b.refreshNs - a.refreshNs) % a.refreshPeriodNs;
    const int64_t slack = std::min(grid, a.refreshPeriodNs - grid);
    CHECK(slack < 2000000);
  }
}

int run() {
  DeviceOptions options;
  std::unique_ptr<Device> device;
  try {
    device = Device::create(builtBackend(), options);
  } catch (const Error& e) {
    const bool unsupported = e.code == kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? kSkip : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  if (device->backend() != Backend::Metal) {
    std::printf("  SKIP: not the Metal backend\n");
    return kSkip;
  }
  const int failuresBefore = g_failures;
  try {
    @autoreleasepool {
      CAMetalLayer* layer = bareLayer();
      checkRefusals(*device, layer);

      SwapchainDesc desc;
      desc.nativeWindow = (__bridge void*)layer;
      desc.width = 64;
      desc.height = 48;
      desc.bufferCount = 3;
      desc.maxLatency = 1;
      desc.allowTearing = true;  // asked for, not available: no flag on macOS
      std::unique_ptr<Swapchain> chain = Swapchain::create(*device, desc);
      CHECK(chain->width() == 64 && chain->height() == 48);
      CHECK(layer.drawableSize.width == 64 && layer.drawableSize.height == 48 && layer.pixelFormat == MTLPixelFormatRGBA8Unorm);
      Texture* first = chain->backBuffer();
      CHECK(first->desc().fmt == Format::RGBA8Unorm && first->width() == 64 && first->height() == 48);
      CHECK((first->desc().usage & (UseRenderTarget | UseCopySrc)) == (UseRenderTarget | UseCopySrc));

      checkPointerRule(*device, *chain, 3);
      checkPresentModes(*device, *chain);
      checkFrameWait(*device, *chain);
      checkPermitIsGpuDone(*device, desc);
      checkShownTimes(*device, *chain);
      checkSpacings();
      checkResize(*device, *chain);
      checkDisplayTiming(*chain);

      chain.reset();
      device->wait(device->mark());
      // A swap chain of two buffers and the clamp of four to three: both make and draw.
      for (const uint32_t count : {2u, 4u}) {
        SwapchainDesc d2 = desc;
        d2.bufferCount = count;
        d2.maxLatency = 2;
        std::unique_ptr<Swapchain> other = Swapchain::create(*device, d2);
        const float colour[4] = {0.5f, 0.5f, 0.5f, 1.0f};
        uint8_t pixel[4] = {};
        frame(*device, *other, PresentMode::Sync, colour, pixel);
        CHECK(closeTo(pixel[0], 0.5f));
        checkPointerRule(*device, *other, count > 3 ? 4u : count);  // four buffers asked for: the wrappers are four, the layer's pool three
      }
    }
  } catch (const Error& e) {
    std::printf("  ERROR: %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  std::printf("Metal swap chain\n");
  return run();
}
