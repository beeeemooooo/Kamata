#pragma once
// Hooks for the tests of the RHI's users, kept off the production interface (rhi/gpu.h).
#include <memory>

#include "rhi/gpu.h"

namespace kamata::rhi {

// `u` becomes `device`'s upscaler of `kind` (a refusing or failing one, to drive a recorder's fallback; null: the device makes its own at the next request). The previous one is destroyed: nothing
// may use it.
void installUpscalerForTest(Device &device, UpscalerKind kind, std::unique_ptr<TemporalUpscaler> u);

// The `afterAllocations`-th allocation of video memory from now on (a texture, a buffer, an acceleration structure's buffer; 0: the next) is refused as the API refuses it when the memory has run out (rhi::kOutOfMemory),
// once; a negative number switches the hook off. Process-wide (the devices of one test share it).
void failAllocationsForTest(long afterAllocations);

// The device is removed as a driver crash would (ID3D12Device5::RemoveDevice): its next present, wait for the GPU or creation fails with `deviceLost`, and the Error carries the report of the loss (`lossReport`). The device cannot be used again.
void removeDeviceForTest(Device &device);

} // namespace kamata::rhi
