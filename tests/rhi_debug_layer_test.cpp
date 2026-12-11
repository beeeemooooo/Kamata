// The RHI's debug layer sink, on every hardware adapter, through rhi/gpu.h only: a valid frame passes with no error, and an invalid call (a render target
// cleared in a state a render target is not in) is caught as rhi::Error with kDebugLayerError at the next submit, with the layer's own text. Without the
// second check "the GPU tests fail on a debug-layer error" would be unverified. Exit code 77: no adapter that can run the renderer, or no debug layer
// (the Graphics Tools feature) on this machine, so that the layer's absence is a skip and never a pass.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

int g_failures = 0;

namespace {

using namespace kamata::rhi;

constexpr int kSkip = 77;

std::shared_ptr<Texture> makeTarget(Device &device) {
  TextureDesc d;
  d.fmt = Format::RGBA8Unorm;
  d.w = d.h = 16;
  d.usage = UseRenderTarget | UseCopySrc;
  d.name = "debug sink target";
  return device.createTexture(d);
}

// A valid frame: the target is declared a render target before it is cleared.
void validFrame(Device &device, Texture &target) {
  CommandList *cl = device.begin();
  cl->use(&target, UseRenderTarget);
  const float clear[4] = {0.25f, 0.5f, 0.75f, 1.0f};
  cl->clearColor(&target, clear);
  device.wait(device.submit(cl));
}

// An invalid one: the clear comes with no use(), so the texture is still in the common state the API does not allow a render target view in.
void invalidFrame(Device &device, Texture &target) {
  CommandList *cl = device.begin();
  const float clear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  cl->clearColor(&target, clear);
  device.submit(cl);
}

int runOn(std::size_t adapter) {
  DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<Device> device;
  try {
    // D3D12 by name: the D3D12 debug layer is what this test exercises (Metal validation is MTL_DEBUG_LAYER, and debugLayerActive() is false there).
    device = Device::create(Backend::D3D12, options);
  } catch (const Error& e) {
    const bool unsupported = e.code == kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? kSkip : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  if (!device->debugLayerActive()) {
    std::printf("  SKIP: no debug layer on this machine (the Graphics Tools feature)\n");
    return kSkip;
  }
  const int failuresBefore = g_failures;
  try {
    const std::shared_ptr<Texture> good = makeTarget(*device);
    validFrame(*device, *good);
    for (const DebugMessage& m : device->takeDebugMessages()) CHECK(!m.error);  // a valid frame throws nothing and leaves no error (a warning is allowed)

    const std::shared_ptr<Texture> bad = makeTarget(*device);
    bool caught = false;
    try {
      invalidFrame(*device, *bad);  // the submit throws: the layer reports a state error when the list is executed
    } catch (const Error& e) {
      caught = e.code == kDebugLayerError;
      std::printf("    caught: %s\n", e.what());
      CHECK(std::string(e.what()).find("ClearRenderTargetView") != std::string::npos);  // the layer's own words, not only the sink's
    }
    CHECK(caught);
    device->flush();
    // The error went out in the exception: it is not reported a second time, and the device is still usable.
    for (const DebugMessage& m : device->takeDebugMessages()) CHECK(!m.error);
    validFrame(*device, *good);
  } catch (const Error& e) {
    std::printf("  ERROR: %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

// A device made without DeviceOptions::debug has no sink even when another device of the process turned the layer on (it is process-wide): the same
// invalid frame throws nothing and the layer is reported inactive.
int checkNoDebugDevice(std::size_t adapter) {
  DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = false;
  const int failuresBefore = g_failures;
  try {
    // D3D12 by name, as above: the test is of the D3D12 debug layer being off when asked (on Metal `debugLayerActive()` is always false, so nothing would be checked).
    const std::unique_ptr<Device> device = Device::create(Backend::D3D12, options);
    CHECK(!device->debugLayerActive());
    const std::shared_ptr<Texture> target = makeTarget(*device);
    invalidFrame(*device, *target);
    device->flush();
    CHECK(device->takeDebugMessages().empty());
  } catch (const Error& e) {
    std::printf("  ERROR (device without the layer): %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  int code = kSkip;
  const std::vector<std::string> adapters = Device::adapters();
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter [%zu]: %s\n", i, adapters[i].c_str());
    int c = runOn(i);
    if (c == 0) c = checkNoDebugDevice(i);
    if (c == 1)
      code = 1;
    else if (c == 0 && code == kSkip)
      code = 0;
  }
  return code;
}
