// rhi/metal/metal_test_hooks.h for the Metal backend (the seam is DeviceImpl::keepLastCommandBuffer and lastGpuMs).
#include "rhi/metal/metal_test_hooks.h"

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

void keepLastCommandBufferForTest(Device &d)
{
    if (DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d))
        impl->keepLastCommandBuffer();
}

double lastGpuMsForTest(Device &d)
{
    DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d);
    return impl != nullptr ? impl->lastGpuMs() : -1.0;
}

uint64_t encodersOpenedForTest(Device &d)
{
    DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d);
    return impl != nullptr ? impl->encodersOpened() : 0;
}

void holdPresentedHandlersForTest(Device &d, uint32_t ms)
{
    if (DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d))
        impl->setTestPresentedHoldMs(ms);
}

uint32_t heapEntriesInUseForTest(Device &d)
{
    DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d);
    return impl != nullptr ? impl->heapEntriesInUse() : 0;
}

size_t pendingResidencyRemovalsForTest(Device &d)
{
    DeviceImpl *impl = dynamic_cast<DeviceImpl *>(&d);
    return impl != nullptr ? impl->pendingResidencyRemovals() : 0;
}

} // namespace kamata::rhi::metal
