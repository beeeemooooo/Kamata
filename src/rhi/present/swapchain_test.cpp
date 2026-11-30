// The swap chain on every hardware adapter, on a window that is made and never shown (no flip on the owner's display, no focus taken, no full screen):
// the buffers are made, a frame is drawn, read back and presented in each mode, the refusals fire, a resize gives new buffers, and the display timing is
// on the steady clock. The debug layer is on, so an invalid call fails the run. Exit codes as the other GPU tests: 77 nothing could run.
//
// What this does not prove: that a picture reaches a screen, how the present modes pace, or the display timing of a window the compositor shows. A hidden
// window is never shown, so nothing is composed for it; pacing is the owner's display run (K3_PLAN section 9). Observed: DXGI does not report such a window
// Occluded (every present said Shown), so the test shows nothing about PresentStatus::Occluded.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "rhi/error.h"
#include "rhi/gpu.h"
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

// One frame: clear to `colour`, copy the picture out, hand the buffer to the display, submit, then present in `mode`. The pixel (0, 0) read back is
// returned in `pixel`.
PresentStatus frame(Device &device, Swapchain &chain, PresentMode mode, const float colour[4], uint8_t pixel[4]) {
  CHECK(chain.waitForFrame(5000));
  Texture *buffer = chain.backBuffer();
  const SubresourceLayout layout = device.copyLayout(Format::RGBA8Unorm, buffer->width(), buffer->height(), 0);
  BufferDesc bd;
  bd.bytes = layout.offset + layout.bytes;
  bd.mem = Memory::Readback;
  const std::shared_ptr<Buffer> readback = device.createBuffer(bd);
  CommandList *cl = device.begin();
  cl->use(buffer, UseRenderTarget);
  cl->clearColor(buffer, colour);
  cl->use(buffer, UseCopySrc);
  cl->copyTextureToBuffer(readback.get(), layout, buffer);
  cl->use(buffer, UsePresent);
  device.wait(device.submit(cl));
  std::memcpy(pixel, readback->mapped() + layout.offset, 4);
  return chain.present(mode);
}

bool closeTo(uint8_t got, float want) { return std::abs(int(got) - int(want * 255.0f + 0.5f)) <= 1; }

HWND hiddenWindow(int w, int h) {
  // STATIC is a class every process has; WS_POPUP without ShowWindow is never mapped to the screen.
  return CreateWindowExW(0, L"STATIC", L"kamata swapchain test (hidden)", WS_POPUP, 0, 0, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

int64_t steadyNowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void checkRefusals(Device &device, HWND window) {
  SwapchainDesc d;
  d.nativeWindow = nullptr;
  bool refused = false;
  try {
    Swapchain::create(device, d);
  } catch (const Error &e) {
    CHECK(e.code == kLimitExceeded);
    refused = true;
  }
  CHECK(refused);  // no window
  d.nativeWindow = window;
  d.bufferCount = 1;
  refused = false;
  try {
    Swapchain::create(device, d);
  } catch (const Error &e) {
    CHECK(e.code == kLimitExceeded);
    refused = true;
  }
  CHECK(refused);  // a flip-model swap chain has two buffers at least
  d.bufferCount = 3;
  d.maxLatency = 4;
  refused = false;
  try {
    Swapchain::create(device, d);
  } catch (const Error &e) {
    CHECK(e.code == kLimitExceeded);
    refused = true;
  }
  CHECK(refused);  // more frames in flight than buffers
}

// The refresh grid arithmetic, no device: the first refresh strictly after a time, for a vblank on either side of it and on the grid exactly.
void checkGrid() {
  DisplayTiming t;
  t.valid = true;
  t.refreshPeriodNs = 4000;
  t.refreshNs = 10000;
  CHECK(t.nextRefreshAfter(10001) == 14000);   // just after a refresh
  CHECK(t.nextRefreshAfter(13999) == 14000);
  CHECK(t.nextRefreshAfter(14000) == 18000);   // on the grid: strictly after
  CHECK(t.nextRefreshAfter(9999) == 10000);    // before the given refresh
  CHECK(t.nextRefreshAfter(10000) == 14000);
  CHECK(t.nextRefreshAfter(6000) == 10000);    // two periods before: on the grid, strictly after goes to the next
  CHECK(t.nextRefreshAfter(5999) == 6000);
  CHECK(t.nextRefreshAfter(-1) == 2000);
}

// Frames in every mode the system offers; each reads back the colour it cleared to.
void checkPresentModes(Device &device, Swapchain &chain) {
  std::vector<PresentMode> modes = {PresentMode::Sync, PresentMode::NoSync, PresentMode::Sync, PresentMode::NoSync};
  if (chain.tearingAvailable()) modes.push_back(PresentMode::Tearing);
  int i = 0, occluded = 0;
  for (const PresentMode mode : modes) {
    const float colour[4] = {0.25f, 0.5f, float(i % 4) * 0.25f, 1.0f};
    uint8_t pixel[4] = {};
    if (frame(device, chain, mode, colour, pixel) == PresentStatus::Occluded) ++occluded;
    CHECK(closeTo(pixel[0], colour[0]) && closeTo(pixel[1], colour[1]) && closeTo(pixel[2], colour[2]) && pixel[3] == 255);
    ++i;
  }
  std::printf("    presents to the hidden window: %d of %d reported Occluded\n", occluded, i);
  if (!chain.tearingAvailable()) {
    bool refused = false;
    try {
      chain.present(PresentMode::Tearing);
    } catch (const Error &e) {
      CHECK(e.code == kLimitExceeded);
      refused = true;
    }
    CHECK(refused);  // Tearing without the system's support is refused before the API sees it
  }
}

// A present with the buffer left in the render-target state is refused: its last use was not use(UsePresent).
void checkPresentFromRenderTargetRefused(Device &device, Swapchain &chain) {
  CHECK(chain.waitForFrame(5000));
  CommandList *cl = device.begin();
  cl->use(chain.backBuffer(), UseRenderTarget);
  device.wait(device.submit(cl));
  bool refused = false;
  try {
    chain.present(PresentMode::NoSync);
  } catch (const Error &e) {
    CHECK(e.code == kLimitExceeded);
    refused = true;
  }
  CHECK(refused);
  cl = device.begin();
  cl->use(chain.backBuffer(), UsePresent);
  device.wait(device.submit(cl));
  chain.present(PresentMode::NoSync);
}

// A resize gives buffers of the new size that draw and present.
void checkResize(Device &device, Swapchain &chain) {
  chain.resize(32, 24);
  CHECK(chain.width() == 32 && chain.height() == 24 && chain.backBuffer()->width() == 32 && chain.backBuffer()->height() == 24);
  const float colour[4] = {1.0f, 0.0f, 0.5f, 1.0f};
  uint8_t pixel[4] = {};
  frame(device, chain, PresentMode::NoSync, colour, pixel);
  CHECK(closeTo(pixel[0], 1.0f) && closeTo(pixel[1], 0.0f) && closeTo(pixel[2], 0.5f));
}

// The display timing, on the steady clock: when the compositor says, its refresh is within a few periods of now (on either side) and its period is a
// real one; the grid arithmetic gives the first refresh after now, less than a period away.
void checkDisplayTiming(Swapchain &chain) {
  const DisplayTiming timing = chain.displayTiming();
  if (timing.valid) {
    const int64_t now = steadyNowNs();
    std::printf("    display: period %.3f ms (%.1f Hz), a refresh %.2f ms from now\n", double(timing.refreshPeriodNs) / 1e6,
                1e9 / double(timing.refreshPeriodNs), double(timing.refreshNs - now) / 1e6);
    CHECK(timing.refreshPeriodNs > 1000000 && timing.refreshPeriodNs < 200000000);
    const int64_t offset = timing.refreshNs - now;
    CHECK(offset < 4 * timing.refreshPeriodNs && -offset < 4 * timing.refreshPeriodNs);
    const int64_t next = timing.nextRefreshAfter(now);
    CHECK(next > now && next - now <= timing.refreshPeriodNs && (next - timing.refreshNs) % timing.refreshPeriodNs == 0);
  } else {
    std::printf("    display timing: not available from the compositor\n");
  }
}

int runOn(std::size_t adapter) {
  DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<Device> device;
  try {
    device = Device::create(Backend::D3D12, options);
  } catch (const Error &e) {
    const bool unsupported = e.code == kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? kSkip : 1;
  }
  std::printf("  %s%s\n", device->adapterName().c_str(), device->debugLayerActive() ? "" : " (no debug layer on this machine)");
  HWND window = hiddenWindow(64, 48);
  if (!window) {
    std::printf("  ERROR: the hidden window could not be made\n");
    return 1;
  }
  const int failuresBefore = g_failures;
  try {
    checkRefusals(*device, window);

    SwapchainDesc desc;
    desc.nativeWindow = window;
    desc.width = 64;
    desc.height = 48;
    desc.allowTearing = true;
    std::unique_ptr<Swapchain> chain = Swapchain::create(*device, desc);
    CHECK(chain->width() == 64 && chain->height() == 48);
    std::printf("    tearing %s\n", chain->tearingAvailable() ? "available" : "not available");
    Texture *first = chain->backBuffer();
    CHECK(first->desc().fmt == Format::RGBA8Unorm && first->width() == 64 && first->height() == 48);

    checkPresentModes(*device, *chain);
    checkPresentFromRenderTargetRefused(*device, *chain);
    checkResize(*device, *chain);
    checkDisplayTiming(*chain);

    chain.reset();
    device->flush();
    for (const DebugMessage &m : device->takeDebugMessages()) CHECK(!m.error);
  } catch (const Error &e) {
    std::printf("  ERROR: %s\n", e.what());
    DestroyWindow(window);
    return 1;
  }
  DestroyWindow(window);
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  checkGrid();
  if (g_failures != 0) return 1;
  int code = kSkip;
  const std::vector<std::string> adapters = Device::adapters();
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter [%zu]: %s\n", i, adapters[i].c_str());
    const int c = runOn(i);
    if (c == 1)
      code = 1;
    else if (c == 0 && code == kSkip)
      code = 0;
  }
  return code;
}
