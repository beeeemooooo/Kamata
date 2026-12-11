// rhi/metal/metal_compute.mm -- the compute half of the command list: the compute encoder and the dispatch, with the (empty) barriers of use() and storageBarrier (K13 phase 2,
// slices B1 and B2). The binder both kinds share (bindLayout, setPipeline, setConstants, setBuffer, the argument ring) is metal_binder.mm; the render half is metal_graphics.mm.
//
// Order. A compute encoder is serial: its dispatches run one after the other, each seeing the writes of the one before. Between encoders the device's fence chain orders the work
// (metal_impl.h), so use() and storageBarrier() have nothing to do in either place.

#import <Metal/Metal.h>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

id<MTLComputeCommandEncoder> CommandListImpl::compute()
{
    if (compute_ == nil)
    {
        endEncoder();
        compute_ = [cb_ computeCommandEncoderWithDispatchType:MTLDispatchTypeSerial];
        device_.noteEncoder();
        chainWait(device_.chain(), compute_);
        bindings_[0].dirty = true; // the new encoder has no argument buffer bound yet
    }
    return compute_;
}

// ---- barriers --------------------------------------------------------------------------------------------------------------------------

// Nothing to do. Inside an open compute encoder the dispatches are serial (MTLDispatchTypeSerial): each one finishes, and its writes are visible, before the next starts, so
// the ordering use() and storageBarrier() ask for is already there; between encoders the fence chain orders the work. A concurrent encoder (dispatches that may
// overlap) would need a memory barrier here; it is a later measurement, not built.
void CommandListImpl::use(Buffer *, uint32_t) {}
void CommandListImpl::use(Texture *, uint32_t, int) {}
void CommandListImpl::storageBarrier(Buffer *) {}

// ---- dispatch ----------------------------------------------------------------------------------------------------

void CommandListImpl::dispatch(uint32_t x, uint32_t y, uint32_t z)
{
    if (!bindings_[0].root || pipeline_ == nil)
        misuse("dispatch", "no compute pipeline is set");
    if (x == 0 || y == 0 || z == 0)
        return;
    @autoreleasepool {
        compute();
        if (encoderPipeline_ != pipeline_)
        {
            [compute_ setComputePipelineState:pipeline_];
            encoderPipeline_ = pipeline_;
        }
        flushArguments(false);
        [compute_ dispatchThreadgroups:MTLSizeMake(x, y, z) threadsPerThreadgroup:threadgroup_];
    }
}

} // namespace kamata::rhi::metal
