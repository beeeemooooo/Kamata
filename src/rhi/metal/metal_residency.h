// rhi/metal/metal_residency.h -- the device's one residency set (K13 phase 2, slice B3; docs/status/k13/phase1.md).
//
// Why. A shader reaches most of what it uses through the descriptor heap's buffer (a table of GPU addresses and handles), which Metal does not follow: whatever it reaches must be
// resident while the shader runs. Slice B1 declared every live heap entry to every encoder (useResources) and measured the cost at 0.26, 2.5 and 34 ms of GPU time a pass with 1000,
// 4000 and 16000 live entries (debt D2046). One MTLResidencySet attached to the command queue makes everything in it resident for every command buffer of the queue, once.
//
// What is in it. Every MTLBuffer and MTLTexture the device makes (createBuffer, createTexture), the descriptor heap and the sampler table, and the null entries' texture and buffers.
// A resource bound directly to an encoder (a vertex or index buffer, a render attachment, a copy's operand, the argument ring) needs no membership, but is a member all the same where
// the device made it: one rule is simpler than two. The argument ring of a command list is the one exception (it is only ever bound directly, and it is replaced when it grows).
//
// When a resource leaves. In its destructor. The RHI's contract (gpu.h, "Everything the device hands out is a shared object"): a resource the GPU may still use is retired
// (Device::retire, rhi/retire_queue.h) and so destroyed only once the fence value it was retired with has passed; the Direct3D 12 device frees a resource's memory at the same moment
// and relies on the same. So removing it from the set at destruction cannot take it from a command buffer that still reads it (one that does is a caller's bug there too).
//
// Changes. add and remove are made from any thread (gpu.h: createBuffer and createTexture are free-threaded; a destruction may be on a loader thread), under one lock. They take effect
// when the set is committed, which the submit thread does once per submit if anything changed (commitIfChanged): not per add. A resource made after the last commit is not resident for
// a command buffer committed before the next one: submit commits first, so every command buffer sees every resource made before its submit.
//
// Removals are spread (D2047). A commit costs about a microsecond for each removal in it (16000 at once: 17.5 ms on the submit thread), so a destruction only queues its removal and each commit applies at most
// kMaxRemovalsPerCommit of them, oldest first. A resource whose removal is queued stays a member (resident, and kept alive by the set) for a few more submits: harmless, since nothing uses it any more. Additions
// are never held back. A queued removal is also applied by a wait() that really blocks (a batch each; a wait whose value has passed does nothing). Once the GPU is idle nothing blocks, so what is still queued stays held until the next submit (or a wait that has to block): the memory is let go late, not lost. Caution: an allocation added again while its removal is still queued would
// be evicted by that removal when it comes (the set holds each allocation once). Allocations are made once and freed once today, so this is not handled; a debug build asserts it (add() of an allocation whose removal is queued).
#pragma once

#import <Metal/Metal.h>

#include <deque>
#include <cstddef>
#include <mutex>
#ifndef NDEBUG
#include <unordered_set>
#endif

namespace kamata::rhi::metal {

class Residency
{
public:
    // Makes the set and attaches it to `queue`. It is empty: activate() follows once the device has added its own members.
    Residency(id<MTLDevice> device, id<MTLCommandQueue> queue);

    // Commits what is in the set and asks for residency once (requesting an empty set does nothing, so this comes after the binding model's members are added).
    void activate();
    void add(id<MTLAllocation> a);
    // Queues the removal (applied by the next commits, kMaxRemovalsPerCommit at a time).
    void remove(id<MTLAllocation> a);
    // Commits the additions and removals made since the last commit; a no-op when there are none. Called before each command buffer is committed.
    void commitIfChanged();

    // The most removals one commit applies: about 1 ms of the thread that commits (a submit once a picture, and a wait() that has to block). An early-returning wait() commits nothing.
    static constexpr size_t kMaxRemovalsPerCommit = 1000;
    // Removals queued and not yet applied (for the tests).
    size_t pendingRemovals();

private:
    id<MTLResidencySet> set_ = nil;
    std::deque<id<MTLAllocation>> removals_; // guarded by lock_
    std::mutex lock_;
    bool changed_ = false;
#ifndef NDEBUG
    std::unordered_set<const void*> queued_; // debug only: the allocations whose removal is queued, for add()'s assert
#endif
};

} // namespace kamata::rhi::metal
