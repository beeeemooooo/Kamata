// rhi/metal/metal_test_hooks.h -- hooks for the Metal backend's tests (K13 phase 2, slice B3 re-review fix 1), in the test-only library kamata_rhi_test_hooks (src/rhi/CMakeLists.txt):
// the program that ships is not linked with it and has no switch for them. No Metal types: a test reaches them through rhi/gpu.h's Device.
#pragma once

#include <cstddef>
#include <cstdint>

namespace kamata::rhi {
class Device;
namespace metal {

// From now on `d` keeps the last command buffer it submits (holding it keeps what it names alive until the next submit), so that lastGpuMsForTest can read its times. No effect when `d`
// is not a Metal device.
void keepLastCommandBufferForTest(Device &d);

// The GPU time of the last command buffer `d` submitted (GPUEndTime - GPUStartTime, in milliseconds), waiting for that buffer to complete first; -1 when none is kept (the hook above was
// not called, or nothing was submitted since) or when `d` is not a Metal device. gpu.h has no such query, and a wall-clock wait around a submit also counts the queue's latency.
double lastGpuMsForTest(Device &d);

// The command encoders `d` has opened so far (render passes, compute and copy encoders, clears and stamps): the difference over a frame is its pass count. 0 when `d` is not a Metal device.
uint64_t encodersOpenedForTest(Device &d);

// From now on the presented handlers of the drawables `d`'s swap chains present do their work `ms` milliseconds late (0: at once): a layer with no window reports a picture as dropped as soon as the GPU has done with it,
// while a window the compositor shows reports it when it is on the glass, a refresh or more later; the swap chain's permit must not wait for that. No effect when `d` is not a Metal device.
void holdPresentedHandlersForTest(Device &d, uint32_t ms);

// The live entries of `d`'s descriptor heap (the sum of the sizes of the descriptor sets alive). 0 when `d` is not a Metal device.
uint32_t heapEntriesInUseForTest(Device &d);

// The removals the residency set has queued and not yet committed (D2047: each submit commits a bounded number). 0 when `d` is not a Metal device.
size_t pendingResidencyRemovalsForTest(Device &d);

} // namespace metal
} // namespace kamata::rhi
