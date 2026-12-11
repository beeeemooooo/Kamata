// rhi/present/swapchain.cpp -- Swapchain::create: the backend's swap chain for the device's backend (see swapchain.h).
#include "rhi/present/swapchain.h"

#include "rhi/error.h"

#ifndef KAMATA_RHI_D3D12   // CMake's KAMATA_RHI_BACKEND (src/rhi/CMakeLists.txt), as in rhi/device_factory.cpp
#define KAMATA_RHI_D3D12 0
#endif
#ifndef KAMATA_RHI_METAL
#define KAMATA_RHI_METAL 0
#endif
// A device whose backend has no swap chain built in is refused with kUnsupportedAdapter, the code a GPU test skips for.

namespace kamata::rhi {

#if KAMATA_RHI_D3D12
namespace d3d12 {
std::unique_ptr<Swapchain> createSwapchain(Device &device, const SwapchainDesc &d);
}
#endif
#if KAMATA_RHI_METAL
namespace metal {
std::unique_ptr<Swapchain> createSwapchain(Device &device, const SwapchainDesc &d);   // metal/metal_swapchain.mm
}
#endif

std::unique_ptr<Swapchain> Swapchain::create(Device &device, const SwapchainDesc &d)
{
#if KAMATA_RHI_D3D12
    if (device.backend() == Backend::D3D12)
        return d3d12::createSwapchain(device, d);
#endif
#if KAMATA_RHI_METAL
    if (device.backend() == Backend::Metal)
        return metal::createSwapchain(device, d);
#endif
    (void)device, (void)d;
    fail(kUnsupportedAdapter, "Swapchain::create: the device's backend has no swap chain built into this program", __FILE__, __LINE__);
}

} // namespace kamata::rhi
