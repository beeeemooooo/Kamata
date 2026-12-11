// rhi/metal/metal_residency.mm -- the device's residency set (metal_residency.h says what is in it and why). K13 phase 2, slice B3. Written fresh for Kamata.
#import <Metal/Metal.h>

#include <cassert>

#include "rhi/error.h"
#include "rhi/metal/metal_residency.h"

namespace kamata::rhi::metal {

Residency::Residency(id<MTLDevice> device, id<MTLCommandQueue> queue)
{
    @autoreleasepool {
        MTLResidencySetDescriptor *d = [[MTLResidencySetDescriptor alloc] init];
        d.label = @"Kamata residency";
        d.initialCapacity = 4096;
        NSError *error = nil;
        set_ = [device newResidencySetWithDescriptor:d error:&error];
        if (set_ == nil)
            fail(kUnsupportedAdapter, "Device::create: the Metal device refused its residency set", __FILE__, __LINE__);
        [queue addResidencySet:set_];
    }
}

void Residency::activate()
{
    std::lock_guard<std::mutex> lock(lock_);
    [set_ commit];
    [set_ requestResidency]; // on a committed set with members: on an empty one it does nothing
    changed_ = false;
}

void Residency::add(id<MTLAllocation> a)
{
    std::lock_guard<std::mutex> lock(lock_);
#ifndef NDEBUG
    assert(queued_.count((__bridge const void*)a) == 0 && "Residency::add of an allocation whose removal is still queued: the deferred remove would evict it");
#endif
    [set_ addAllocation:a];
    changed_ = true;
}

void Residency::remove(id<MTLAllocation> a)
{
    std::lock_guard<std::mutex> lock(lock_);
    removals_.push_back(a);
#ifndef NDEBUG
    queued_.insert((__bridge const void*)a);
#endif
    changed_ = true;
}

size_t Residency::pendingRemovals()
{
    std::lock_guard<std::mutex> lock(lock_);
    return removals_.size();
}

void Residency::commitIfChanged()
{
    std::lock_guard<std::mutex> lock(lock_);
    if (!changed_)
        return;
    for (size_t n = 0; n < kMaxRemovalsPerCommit && !removals_.empty(); ++n)
    {
        [set_ removeAllocation:removals_.front()];
#ifndef NDEBUG
        queued_.erase((__bridge const void*)removals_.front());
#endif
        removals_.pop_front();
    }
    [set_ commit];
    changed_ = !removals_.empty(); // the rest follows at the next submits
}

} // namespace kamata::rhi::metal
