// The device factory in a build without the Direct3D 12 backend (macOS, K13: docs/status/k13/phase1.md): Device::create refuses Direct3D 12 with
// kUnsupportedAdapter, and makes a Metal device (or refuses it the same way when the Mac has none), the one code a GPU test may skip for (rhi/error.h), naming the backend it lacks; the adapters listed are the built backend's,
// each with a name; the car split's default is `resolveCarSplit`'s for either backend. Registered only in a build without Direct3D 12.
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

#include "rhi/gpu.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

int main() {
  using namespace kamata::rhi;
  for (const std::string& name : Device::adapters()) CHECK(!name.empty());
  CHECK(std::strcmp(backendName(Backend::Metal), "Metal") == 0);
  bool refused = false;
  try {
    (void)Device::create(Backend::D3D12, DeviceOptions{});
  } catch (const Error& e) {
    refused = true;
    CHECK(e.code == kUnsupportedAdapter);
    CHECK(std::strstr(e.what(), "Direct3D 12 backend is not built") != nullptr);
  }
  CHECK(refused);
  CHECK(builtBackend() == Backend::Metal);
  // The car split's default (`resolveCarSplit`, both backends' one answer): on for Metal, off for Direct3D 12, the option over either.
  CHECK(resolveCarSplit(std::nullopt, Backend::Metal) && !resolveCarSplit(std::nullopt, Backend::D3D12));
  CHECK(resolveCarSplit(true, Backend::Metal) && resolveCarSplit(true, Backend::D3D12));
  CHECK(!resolveCarSplit(false, Backend::Metal) && !resolveCarSplit(false, Backend::D3D12));
  // A Metal device is made, or refused with kUnsupportedAdapter when the Mac has no usable adapter (the one code a GPU test skips for).
  try {
    const std::unique_ptr<Device> device = Device::create(Backend::Metal, DeviceOptions{});
    CHECK(device != nullptr);
    CHECK(device->backend() == Backend::Metal);
    CHECK(!device->adapterName().empty());
    CHECK(device->caps().splitCarItems);   // the default taken
  } catch (const Error& e) {
    CHECK(e.code == kUnsupportedAdapter);
    CHECK(Device::adapters().empty());
  }
  // An adapter that does not exist is refused the same way.
  bool unknownRefused = false;
  try {
    DeviceOptions o;
    o.adapter = "no such adapter";
    (void)Device::create(Backend::Metal, o);
  } catch (const Error& e) {
    unknownRefused = e.code == kUnsupportedAdapter;
  }
  CHECK(unknownRefused);
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
