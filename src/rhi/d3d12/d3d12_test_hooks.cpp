// rhi/test_hooks.h for Direct3D 12.
#include "rhi/test_hooks.h"

#include "rhi/d3d12/d3d12_impl.h"
#include "rhi/d3d12/d3d12_removal.h"

namespace kamata::rhi {

void failAllocationsForTest(long afterAllocations) { d3d12::setAllocationFailure(afterAllocations); }

void answerCopyLayoutsAsInvalidForTest(bool on) { d3d12::setCopyLayoutRefusal(on); }

void removeDeviceForTest(Device &device)
{
    auto &impl = static_cast<d3d12::DeviceImpl &>(device);
    GPU_CHECK(impl.dev5() ? S_OK : E_NOINTERFACE);
    impl.dev5()->RemoveDevice();
}

void installUpscalerForTest(Device &device, UpscalerKind kind, std::unique_ptr<TemporalUpscaler> u)
{
    static_cast<d3d12::DeviceImpl &>(device).installUpscaler(kind, std::move(u));
}

} // namespace kamata::rhi
