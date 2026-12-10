// rhi/metal/metal_timestamps.mm -- GPU timestamps (K13 phase 2, slice A). Written fresh for Kamata.
//
// A TimestampSet is an MTLCounterSampleBuffer of the common timestamp counter plus a shared buffer the stamps are resolved into. Apple GPUs sample only
// at the boundaries of an encoder (MTLCounterSamplingPointAtStageBoundary), so `CommandList::timestamp` is a small copy pass whose start is stamped
// (metal_commands.mm): the stamp is the time the GPU began that pass, which is after the passes recorded before it began, not after they finished (a
// pass may overlap the next on a tile-based GPU). The tick is the GPU's own; Caps::timestampFrequency is measured against the host clock here.
//
// Stamps are resolved on the CPU (resolveCounterRange) by readTimestamps, which gpu.h calls on a set the GPU is done with; CommandList::resolveTimestamps
// only checks its range. A GPU resolve (a blit's resolveCounters) in the same command buffer as the stamp passes read the last stamp before it as 0 in
// about one run in six on the M3 Pro (2026-12-07): a stage-boundary sample is not yet written when a later encoder of that buffer resolves it.
#import <Metal/Metal.h>

#include <chrono>
#include <thread>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

uint64_t gpuTimestampFrequency(id<MTLDevice> device)
{
    MTLTimestamp cpu0 = 0, gpu0 = 0, cpu1 = 0, gpu1 = 0; // the CPU's in nanoseconds
    [device sampleTimestamps:&cpu0 gpuTimestamp:&gpu0];
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    [device sampleTimestamps:&cpu1 gpuTimestamp:&gpu1];
    if (cpu1 <= cpu0 || gpu1 <= gpu0)
        return 0;
    // Both clocks were read together at each end, so the ratio of the two spans does not depend on the sleep's accuracy.
    return uint64_t(double(gpu1 - gpu0) * 1e9 / double(cpu1 - cpu0));
}

std::shared_ptr<TimestampSet> DeviceImpl::createTimestamps(uint32_t count)
{
    @autoreleasepool {
        if (!timestampsSupported_)
            fail(kUnsupportedAdapter, "createTimestamps: this GPU cannot sample timestamps at encoder boundaries", __FILE__, __LINE__);
        if (count == 0)
            fail(kLimitExceeded, "createTimestamps: no timestamps asked for", __FILE__, __LINE__);
        MTLCounterSampleBufferDescriptor *d = [[MTLCounterSampleBufferDescriptor alloc] init];
        d.counterSet = timestampSet_;
        d.storageMode = MTLStorageModeShared;
        d.sampleCount = count;
        NSError *error = nil;
        id<MTLCounterSampleBuffer> samples = [device_ newCounterSampleBufferWithDescriptor:d error:&error];
        if (samples == nil)
        {
            const std::string message = std::string("createTimestamps: the GPU refused a counter sample buffer: ") +
                                        (error ? error.localizedDescription.UTF8String : "no error given");
            fail(kLimitExceeded, message.c_str(), __FILE__, __LINE__);
        }
        return std::make_shared<TimestampsImpl>(samples, count);
    }
}

void DeviceImpl::readTimestamps(TimestampSet &s, uint32_t first, uint32_t count, uint64_t *out)
{
    TimestampsImpl &t = static_cast<TimestampsImpl &>(s);
    if (uint64_t(first) + count > t.count())
        fail(kLimitExceeded, "readTimestamps: the range is past the set", __FILE__, __LINE__);
    if (count == 0)
        return;
    @autoreleasepool {
        NSData *data = [t.samples resolveCounterRange:NSMakeRange(first, count)];
        if (data == nil || data.length < size_t(count) * sizeof(MTLCounterResultTimestamp))
            fail(kLimitExceeded, "readTimestamps: the GPU's counters could not be resolved", __FILE__, __LINE__);
        const MTLCounterResultTimestamp *stamps = static_cast<const MTLCounterResultTimestamp *>(data.bytes);
        for (uint32_t i = 0; i < count; ++i)
            out[i] = stamps[i].timestamp;
    }
}

} // namespace kamata::rhi::metal
