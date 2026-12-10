// Moved from rhi/d3d12/d3d12_device.cpp (K13 phase 1); that file was imported from Fukami (rrv-recomp) src/gsx/gpu/d3d12/d3d12_device.cpp at commit
// a8f9d66b23607a8492b85311743d8dcc9da4a64f (verbatim copy: commit 1acf869 of k0/gpu-import), GPL-3.0, imported with the owner's OK (2026-11-01), then adapted in Kamata.
// Audit: docs/research/gsx-import-audit.md.
//
// rhi/device_factory.cpp -- Device::create, Device::adapters and backendName: which backend a device is made with. The backend built is CMake's
// KAMATA_RHI_BACKEND, seen here as KAMATA_RHI_D3D12 or KAMATA_RHI_METAL (present/swapchain.cpp dispatches the swap chain on the same defines). Each
// backend exposes create and listAdapters in its own namespace. A backend that is not built is refused by name with kUnsupportedAdapter, the code
// every caller that needs a GPU already treats as "no adapter" (tests skip with 77): on macOS (K13, docs/status/k13/phase1.md) every caller that asks
// for Direct3D 12 skips.
#include "rhi/gpu.h"

#include <cstdio>

#ifndef KAMATA_RHI_D3D12
#define KAMATA_RHI_D3D12 0
#endif
#ifndef KAMATA_RHI_METAL
#define KAMATA_RHI_METAL 0
#endif

namespace kamata::rhi {

const char *backendName(Backend b)
{
    switch (b) {
    case Backend::D3D12: return "Direct3D 12";
    case Backend::Metal: return "Metal";
    }
    return "?";
}

#if KAMATA_RHI_D3D12
namespace d3d12 {
std::unique_ptr<Device> create(const DeviceOptions &o);
std::vector<std::string> listAdapters();
}
#endif
#if KAMATA_RHI_METAL
namespace metal {
std::unique_ptr<Device> create(const DeviceOptions &o);   // metal/metal_device.mm
std::vector<std::string> listAdapters();
}
#endif

bool resolveCarSplit(std::optional<bool> asked, Backend b)
{
    return asked.value_or(b == Backend::Metal);
}

Backend builtBackend()
{
#if KAMATA_RHI_METAL
    return Backend::Metal;
#else
    return Backend::D3D12;
#endif
}

std::vector<std::string> Device::adapters()
{
#if KAMATA_RHI_D3D12
    return d3d12::listAdapters();
#elif KAMATA_RHI_METAL
    return metal::listAdapters();
#else // kept on purpose: a build with no backend (none today) lists no adapter
    return {};
#endif
}

std::unique_ptr<Device> Device::create(Backend b, const DeviceOptions &o)
{
#if KAMATA_RHI_D3D12
    if (b == Backend::D3D12)
        return d3d12::create(o);
#endif
#if KAMATA_RHI_METAL
    if (b == Backend::Metal)
        return metal::create(o);
#endif
    (void)o;
    char message[100];
    std::snprintf(message, sizeof message, "Device::create: the %s backend is not built into this program", backendName(b));
    fail(kUnsupportedAdapter, message, __FILE__, __LINE__);
}

} // namespace kamata::rhi
