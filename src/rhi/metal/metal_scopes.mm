// rhi/metal/metal_scopes.mm -- named scopes with GPU times (K13 phase 3, slice 12; docs/status/k13/phase1.md). Written fresh for Kamata; gpu.h ("named scopes") says what a scope is and Direct3D 12's
// d3d12_scope_timer.cpp is the reference for what comes back.
//
// A scope is a debug group of the command buffer (what a GPU capture shows) and, when the GPU can stamp, two stamps. Apple GPUs sample only at the boundaries of an encoder, so each boundary of a scope
// is an empty copy pass whose END is stamped: the pass waits for the device's fence chain (metal_impl.h, "Order"), so it ends after every encoder before it has finished, and the next encoder waits for it, so
// it ends before the scope's first work starts. (The START of a pass is sampled before its fence wait: the stamp of timestamp() says when the pass began, not when the work before it finished: this is
// why a scope's boundary stamps the end.) The scope's time is the difference of its two stamps, and a scope that holds a clear, a draw or a dispatch is timed over the encoders it opened.
//
// The cost: two small encoders a scope (the render pass that a scope interrupts is continued afterwards, as before this slice: a scope has always ended the open encoder). The stamps are read by the
// command buffer's completion handler, a few microseconds after the GPU finished, and queued for takeScopeTimes with the fence value of the list's submission. `endHostNs` is the end stamp on the steady
// clock (CLOCK_MONOTONIC_RAW, which is std::chrono::steady_clock's on macOS): the device's GPU/CPU calibration pair is read in the handler and the stamp's age subtracted in GPU ticks.
#import <Metal/Metal.h>

#include <algorithm>
#include <ctime>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

std::shared_ptr<StampSet> DeviceImpl::acquireStamps()
{
    if (!timestampsSupported_ || !passTimes())
        return nullptr;
    std::lock_guard<std::mutex> lock(stampLock_);
    for (const std::shared_ptr<StampSet> &s : stampPool_)
        if (!s->busy.exchange(true))
            return s;
    @autoreleasepool {
        MTLCounterSampleBufferDescriptor *d = [[MTLCounterSampleBufferDescriptor alloc] init];
        d.counterSet = timestampSet_;
        d.storageMode = MTLStorageModeShared;
        d.sampleCount = kMaxScopeStamps;
        d.label = @"scope stamps";
        NSError *error = nil;
        id<MTLCounterSampleBuffer> samples = [device_ newCounterSampleBufferWithDescriptor:d error:&error];
        if (samples == nil)
            return nullptr; // the scope is untimed: it is still a debug group
        auto set = std::make_shared<StampSet>();
        set->samples = samples;
        set->busy = true;
        stampPool_.push_back(set);
        return set;
    }
}

namespace {

// The times of a batch whose command buffer has finished, appended to the sink's (its lock is held). The stamps are read, the set is free again, and a scope that was not sampled gets no time.
void resolveBatch(ScopeBatch &batch, ScopeSink &sink)
{
    if (batch.resolved)
        return;
    batch.resolved = true;
    uint64_t ticks[kMaxScopeStamps] = {};
    bool read = false;
    @autoreleasepool {
        NSData *data = [batch.stamps->samples resolveCounterRange:NSMakeRange(0, batch.stampCount)];
        if (data != nil && data.length >= size_t(batch.stampCount) * sizeof(MTLCounterResultTimestamp))
        {
            const MTLCounterResultTimestamp *r = static_cast<const MTLCounterResultTimestamp *>(data.bytes);
            for (uint32_t i = 0; i < batch.stampCount; ++i)
                ticks[i] = r[i].timestamp;
            read = true;
        }
    }
    batch.stamps->busy = false;
    if (!read || batch.frequency == 0)
        return;
    MTLTimestamp cpu = 0, gpu = 0;
    [batch.device sampleTimestamps:&cpu gpuTimestamp:&gpu];
    const int64_t steadyNow = int64_t(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW));
    const auto toNs = [&](uint64_t t) { return uint64_t((__uint128_t(t) * 1000000000u) / batch.frequency); };
    for (const ScopeRecord &s : batch.scopes)
    {
        const uint64_t b = ticks[s.begin], e = ticks[s.end];
        if (b == MTLCounterErrorValue || e == MTLCounterErrorValue || e < b)
            continue; // not sampled: no time is made up for it
        ScopeTime t;
        t.name = s.name;
        t.list = batch.fence;
        t.beginNs = toNs(b);
        t.endNs = toNs(e);
        t.ns = t.endNs - t.beginNs;
        const int64_t age = int64_t(toNs(gpu)) - int64_t(t.endNs); // how long ago the scope ended, on the GPU's clock
        t.endHostNs = uint64_t(steadyNow - age);
        sink.times.push_back(t);
    }
}

} // namespace

void DeviceImpl::takeScopeTimes(std::vector<ScopeTime> &out)
{
    const uint64_t done = event_.signaledValue;
    std::lock_guard<std::mutex> lock(scopeSink_->lock);
    std::vector<std::shared_ptr<ScopeBatch>> &pending = scopeSink_->pending;
    for (const std::shared_ptr<ScopeBatch> &b : pending)
        if (b->fence <= done)
            resolveBatch(*b, *scopeSink_);
    pending.erase(std::remove_if(pending.begin(), pending.end(), [](const std::shared_ptr<ScopeBatch> &b) { return b->resolved; }), pending.end());
    std::stable_sort(scopeSink_->times.begin(), scopeSink_->times.end(), [](const ScopeTime &a, const ScopeTime &b) { return a.list < b.list; });
    out.insert(out.end(), scopeSink_->times.begin(), scopeSink_->times.end());
    scopeSink_->times.clear();
}

void DeviceImpl::addScopeHandler(id<MTLCommandBuffer> cb, std::shared_ptr<ScopeBatch> scopes, uint64_t fence)
{
    scopes->device = device_;
    scopes->frequency = caps_.timestampFrequency;
    scopes->fence = fence;
    std::shared_ptr<ScopeSink> sink = scopeSink_;
    {
        std::lock_guard<std::mutex> lock(sink->lock);
        sink->pending.push_back(scopes);
    }
    [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
        std::lock_guard<std::mutex> lock(sink->lock);
        if (done.error != nil)
        {
            scopes->resolved = true; // a failed buffer's stamps are not read
            scopes->stamps->busy = false;
            return;
        }
        resolveBatch(*scopes, *sink);
    }];
}

// A list with no stamps (pass timing off) still tells when the GPU ended it: one ScopeTime named "gpu list", with the command buffer's GPUEndTime moved to the steady clock. It feeds what the host reads of a
// list (`gpuEndFromStartNs`: the presenter's noteGpuCost, the refresh monitor, the rate ladder) at no GPU cost, and tells the frame log's collector that the list is finished. GPUStartTime/GPUEndTime are
// CACurrentMediaTime's clock (CLOCK_UPTIME_RAW), which does not count the machine's sleep; steady_clock here is CLOCK_MONOTONIC_RAW, which does: the difference of the two clocks, read here, moves it.
void DeviceImpl::addListEndHandler(id<MTLCommandBuffer> cb, uint64_t fence)
{
    std::shared_ptr<ScopeSink> sink = scopeSink_;
    [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
        if (done.error != nil || !(done.GPUEndTime > 0.0))
            return;
        const int64_t toSteady = int64_t(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)) - int64_t(clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
        ScopeTime t;
        t.name = "gpu list";
        t.list = fence;
        t.beginNs = uint64_t(done.GPUStartTime * 1e9);
        t.endNs = uint64_t(done.GPUEndTime * 1e9);
        t.ns = t.endNs > t.beginNs ? t.endNs - t.beginNs : 0;
        t.endHostNs = uint64_t(int64_t(t.endNs) + toSteady);
        std::lock_guard<std::mutex> lock(sink->lock);
        sink->times.push_back(t);
    }];
}

std::shared_ptr<ScopeBatch> CommandListImpl::takeScopes()
{
    if (scopes_)
        scopes_->stampCount = stampCount_;
    std::shared_ptr<ScopeBatch> out = std::move(scopes_);
    scopes_.reset();
    openScopeRecords_.clear();
    return out;
}

void CommandListImpl::stampScope(uint32_t stamp)
{
    MTLBlitPassDescriptor *pass = [MTLBlitPassDescriptor blitPassDescriptor];
    pass.sampleBufferAttachments[0].sampleBuffer = scopes_->stamps->samples;
    pass.sampleBufferAttachments[0].startOfEncoderSampleIndex = MTLCounterDontSample;
    pass.sampleBufferAttachments[0].endOfEncoderSampleIndex = stamp;
    id<MTLBlitCommandEncoder> e = [cb_ blitCommandEncoderWithDescriptor:pass];
    device_.noteEncoder();
    chainWait(device_.chain(), e);
    [e fillBuffer:device_.scratch() range:NSMakeRange(0, 4) value:0]; // so that the pass is not dropped as empty
    chainSignal(device_.chain(), e);
    [e endEncoding];
}

void CommandListImpl::beginScope(const char *name)
{
    if (scopeDepth_ >= kMaxScopeDepth || scopeCount_ >= kMaxScopesPerList)
        misuse("beginScope", "too many scopes (kMaxScopeDepth deep, kMaxScopesPerList in one list)");
    @autoreleasepool {
        endEncoder(); // a debug group of the command buffer is between encoders
        [cb_ pushDebugGroup:[NSString stringWithUTF8String:name ? name : "?"]];
        if (!scopes_)
        {
            std::shared_ptr<StampSet> stamps = device_.acquireStamps();
            if (stamps)
            {
                scopes_ = std::make_shared<ScopeBatch>();
                scopes_->stamps = std::move(stamps);
                stampCount_ = 0;
            }
        }
        if (scopes_)
        {
            const uint32_t stamp = stampCount_++;
            stampScope(stamp);
            scopes_->scopes.push_back({name, stamp, 0});
            openScopeRecords_.push_back(uint32_t(scopes_->scopes.size() - 1));
        }
        else
            openScopeRecords_.push_back(UINT32_MAX); // untimed
    }
    ++scopeDepth_, ++scopeCount_;
}

void CommandListImpl::endScope()
{
    if (scopeDepth_ == 0)
        misuse("endScope", "no scope is open");
    @autoreleasepool {
        endEncoder();
        const uint32_t record = openScopeRecords_.back();
        openScopeRecords_.pop_back();
        if (record != UINT32_MAX)
        {
            const uint32_t stamp = stampCount_++;
            stampScope(stamp);
            scopes_->scopes[record].end = stamp;
        }
        [cb_ popDebugGroup];
    }
    --scopeDepth_;
}

} // namespace kamata::rhi::metal
