// rhi/metal/metal_device.mm -- the Metal backend's device (K13 phase 2, slices A and B1, docs/status/k13/phase1.md): the adapters and `create` that rhi/device_factory.cpp
// calls, the device's queue and fence (an MTLSharedEvent: its value is the fence value), the retire queue's use, the command-list pool, the hand-over to the binding model
// (metal_binding.h), and what is refused (graphics pipelines and indirect execution: not yet on Metal; acceleration structures: the Mac has no ray tracing). Written fresh for Kamata in Objective-C++ with ARC; the Direct3D 12 backend
// (d3d12_device.cpp, d3d12_queue.cpp) is the reference for what each call means.
#import <Metal/Metal.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "rhi/metal/metal_impl.h"
#include "rhi/metal/metal_layout.h"

namespace kamata::rhi::metal {

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string nameOf(id<MTLDevice> d) { return std::string(d.name.UTF8String); }

// The text of rhi::Error::lossReport: the error's description, then what Metal says of each encoder of the buffer (its label, its state, the signposts it
// reached: MTLCommandBufferEncoderInfoErrorKey), which names the pass that faulted.
std::string describeFailure(NSError *error)
{
    std::string report = std::string(error.domain.UTF8String) + " " + std::to_string(long(error.code)) + ": " + error.localizedDescription.UTF8String;
    NSString *reason = error.localizedFailureReason;
    if (reason.length)
        report += std::string("\n  reason: ") + reason.UTF8String;
    NSArray *encoders = error.userInfo[MTLCommandBufferEncoderInfoErrorKey];
    for (id<MTLCommandBufferEncoderInfo> info in encoders)
    {
        const char *state = "unknown";
        switch (info.errorState)
        {
        case MTLCommandEncoderErrorStateCompleted: state = "completed"; break;
        case MTLCommandEncoderErrorStateAffected: state = "affected"; break;
        case MTLCommandEncoderErrorStatePending: state = "pending"; break;
        case MTLCommandEncoderErrorStateFaulted: state = "faulted"; break;
        default: break;
        }
        report += std::string("\n  encoder '") + (info.label ? info.label.UTF8String : "") + "': " + state;
        for (NSString *signpost in info.debugSignposts)
            report += std::string("\n    signpost: ") + signpost.UTF8String;
    }
    return report;
}

// The adapter asked for: a position in listAdapters() or a part of its name (case-insensitive); empty: the system's default. Throws kUnsupportedAdapter when
// there is none or it is not a Metal 3 GPU (the binding model of the later slices needs argument buffers tier 2, which Metal 3 has).
id<MTLDevice> chooseDevice(const std::string &want)
{
    id<MTLDevice> chosen = nil;
    NSArray<id<MTLDevice>> *all = MTLCopyAllDevices();
    if (want.empty())
        chosen = MTLCreateSystemDefaultDevice();
    else if (std::all_of(want.begin(), want.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
    {
        const unsigned long index = std::stoul(want);
        if (index < all.count)
            chosen = all[index];
    }
    else
        for (id<MTLDevice> d in all)
            if (lower(nameOf(d)).find(lower(want)) != std::string::npos)
            {
                chosen = d;
                break;
            }
    if (chosen == nil)
    {
        std::string message = "Device::create: no Metal device on this Mac";
        if (!want.empty())
        {
            message = "Device::create: no Metal adapter matches '" + want + "' (";
            for (id<MTLDevice> d in all)
                message += nameOf(d) + "; ";
            message += ")";
        }
        fail(kUnsupportedAdapter, message.c_str(), __FILE__, __LINE__);
    }
    if (![chosen supportsFamily:MTLGPUFamilyMetal3])
        fail(kUnsupportedAdapter, ("Device::create: " + nameOf(chosen) + " is not a Metal 3 GPU").c_str(), __FILE__, __LINE__);
    return chosen;
}

} // namespace

std::vector<std::string> listAdapters()
{
    std::vector<std::string> names;
    @autoreleasepool {
        for (id<MTLDevice> device in MTLCopyAllDevices())
            names.push_back(nameOf(device));
    }
    return names;
}

std::unique_ptr<Device> create(const DeviceOptions &o)
{
    @autoreleasepool {
        return std::make_unique<DeviceImpl>(o, chooseDevice(o.adapter));
    }
}

DeviceImpl::DeviceImpl(const DeviceOptions &o, id<MTLDevice> device) : device_(device), passStamps_(o.passTimings), retire_(o.parkedMs)
{
    queue_ = [device_ newCommandQueue];
    event_ = [device_ newSharedEvent];
    scratch_ = [device_ newBufferWithLength:256 options:MTLResourceStorageModePrivate];
    if (queue_ == nil || event_ == nil || scratch_ == nil)
        fail(kUnsupportedAdapter, "Device::create: the Metal device refused its queue", __FILE__, __LINE__);
    queue_.label = @"Kamata";
    // The fence chain starts with an update, so that the first encoder's wait has something to wait for.
    chain_ = [device_ newFence];
    if (chain_ == nil)
        fail(kUnsupportedAdapter, "Device::create: the Metal device refused its fence", __FILE__, __LINE__);
    chain_.label = @"Kamata fence chain";
    {
        id<MTLCommandBuffer> first = [queue_ commandBuffer];
        id<MTLBlitCommandEncoder> e = [first blitCommandEncoder];
        [e fillBuffer:scratch_ range:NSMakeRange(0, 4) value:0];
        chainSignal(chain_, e);
        [e endEncoding];
        [first commit];
    }
    for (id<MTLCounterSet> set in device_.counterSets)
        if ([set.name isEqualToString:MTLCommonCounterSetTimestamp])
            timestampSet_ = set;
    // Timestamps are written at encoder boundaries (the stage-boundary sampling every Apple GPU has); a device without them has frequency 0 and createTimestamps refuses.
    timestampsSupported_ = timestampSet_ != nil && [device_ supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary];
    caps_.rayQuery = false;
    caps_.shaderStencilRef = false;
    caps_.splitCarItems = resolveCarSplit(o.carSplit, Backend::Metal);   // on unless asked off (gpu.h)
    caps_.timestampFrequency = timestampsSupported_ ? gpuTimestampFrequency(device_) : 0;
    timestampsSupported_ = timestampsSupported_ && caps_.timestampFrequency != 0;
    residency_ = std::make_shared<Residency>(device_, queue_);
    binding_ = BindingModel::make(device_, o.anisotropy, residency_);
    residency_->activate();
}

DeviceImpl::~DeviceImpl()
{
    flushForTeardown();
    retire_.clear();
    lists_.clear();
}

std::string DeviceImpl::adapterName() const
{
    @autoreleasepool {
        return nameOf(device_);
    }
}

MemoryInfo DeviceImpl::memoryInfo()
{
    @autoreleasepool {
        MemoryInfo m;
        m.valid = true;
        m.localUsage = device_.currentAllocatedSize;
        m.localBudget = device_.recommendedMaxWorkingSetSize; // the memory is unified: there is no non-local segment
        return m;
    }
}

bool DeviceImpl::supports(Format f, uint32_t formatUse) const { return formatSupports(device_, f, formatUse); }

SubresourceLayout DeviceImpl::copyLayout(Format f, uint32_t w, uint32_t h, uint64_t baseOffset) const { return layoutOne(f, w, h, baseOffset); }

void DeviceImpl::copyLayoutChain(Format f, uint32_t w, uint32_t h, uint32_t levels, uint64_t baseOffset, SubresourceLayout *out) const
{
    layoutChain(f, w, h, levels, baseOffset, out);
}

// ---- the binding model, and what is refused -------------------------------------------------------------------------------------------------

std::shared_ptr<DescriptorSet> DeviceImpl::createDescriptorSet(uint32_t count, const char *name)
{
    if (!binding_)
        unsupported("createDescriptorSet (this build has no Metal Shader Converter)");
    return binding_->createSet(count, name);
}

std::shared_ptr<Pipeline> DeviceImpl::computePipeline(const Layout &l, const ShaderRef &cs)
{
    if (!binding_)
        unsupported("computePipeline (this build has no Metal Shader Converter)");
    return binding_->computePipeline(l, cs);
}

// The Mac has no ray tracing (owner, 2026-12-07): these refuse for good, and Caps::rayQuery stays false.
std::shared_ptr<AccelStruct> DeviceImpl::createBlas(const BlasDesc &) { noRayTracing("createBlas"); }
std::shared_ptr<AccelStruct> DeviceImpl::createTlas(const TlasDesc &) { noRayTracing("createTlas"); }
std::shared_ptr<AccelStruct> DeviceImpl::createCompactedBlas(const AccelStruct &) { noRayTracing("createCompactedBlas"); }
std::shared_ptr<Pipeline> DeviceImpl::graphicsPipeline(const GraphicsDesc &d)
{
    if (!binding_)
        unsupported("graphicsPipeline (this build has no Metal Shader Converter)");
    return binding_->graphicsPipeline(d);
}
std::shared_ptr<IndirectSignature> DeviceImpl::indirectSignature(const Layout &, uint8_t, uint32_t) { unsupported("indirectSignature"); }

TemporalUpscaler *DeviceImpl::upscaler(UpscalerKind, std::string &why)
{
    why = "no temporal upscaler on Metal yet (K13 phase 2: MetalFX comes last)";
    return nullptr;
}


long DeviceImpl::removedReason()
{
    std::lock_guard<std::mutex> lock(failure_->lock);
    return failure_->lost ? failure_->code : 0; // the MTLCommandBufferError code of the first failure that is not an out-of-memory
}

// ---- command lists and the fence ---------------------------------------------------------------------------------------------------------

CommandList *DeviceImpl::begin()
{
    @autoreleasepool {
        retire_.collect(completed());
        CommandListImpl *w;
        {
            std::lock_guard<std::mutex> lock(listLock_);
            // gpu.h: a list whose last submission the GPU is past, else a new one (the pool is as large as the frames in flight). Its argument ring is free with it.
            const uint64_t done = completed();
            auto ready = std::find_if(freeLists_.rbegin(), freeLists_.rend(), [done](const CommandListImpl *l) { return l->lastFence() <= done; });
            if (ready != freeLists_.rend())
            {
                w = *ready;
                freeLists_.erase(std::next(ready).base());
            }
            else
            {
                lists_.push_back(std::make_unique<CommandListImpl>(*this));
                w = lists_.back().get();
            }
        }
        w->open([queue_ commandBuffer]);
        return w;
    }
}

uint64_t DeviceImpl::commit(id<MTLCommandBuffer> cb, bool afterSubmitted, std::shared_ptr<ScopeBatch> scopes, bool isList)
{
    std::shared_ptr<FailureState> failure = failure_;
    [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
        NSError *error = done.error;
        if (error == nil)
            return;
        std::lock_guard<std::mutex> lock(failure->lock);
        if (!failure->text.empty())
            return; // the first failure is the one told
        failure->text = std::string(error.localizedDescription.UTF8String);
        failure->code = long(error.code);
        failure->outOfMemory = error.code == MTLCommandBufferErrorOutOfMemory;
        // Anything but running out of memory (a timeout, a page-out, a revoked access, a fault, a removed device) leaves the GPU's state unknown, as a removed
        // Direct3D 12 device does: the caller gets deviceLost, and removedReason() the code.
        failure->lost = !failure->outOfMemory;
        failure->report = describeFailure(error);
    }];
    residency_->commitIfChanged(); // what was made or destroyed since the last submit is resident (or gone) for this buffer
    std::lock_guard<std::mutex> lock(queueLock_);
    if (afterSubmitted && fenceValue_ != 0)
        [cb encodeWaitForEvent:event_ value:fenceValue_];
    const uint64_t value = ++fenceValue_;
    if (scopes)
        addScopeHandler(cb, std::move(scopes), value);
    else if (isList && !passTimes())
        addListEndHandler(cb, value);
    [cb encodeSignalEvent:event_ value:value];
    [cb commit];
    if (probe_)
        lastCb_ = cb;
    return value;
}

void DeviceImpl::throwFailure()
{
    bool lost, oom;
    std::string text, report;
    {
        std::lock_guard<std::mutex> lock(failure_->lock);
        if (failure_->text.empty())
            return;
        text = failure_->text, report = failure_->report, lost = failure_->lost, oom = failure_->outOfMemory;
    }
    const std::string message = "a command buffer failed: " + text;
    fail(oom ? kOutOfMemory : kLimitExceeded, message.c_str(), __FILE__, __LINE__, lost, lost ? std::make_shared<const std::string>(std::move(report)) : nullptr);
}

uint64_t DeviceImpl::submit(CommandList *cl)
{
    @autoreleasepool {
        CommandListImpl *c = static_cast<CommandListImpl *>(cl);
        const bool scopeOpen = c->openScopes() != 0;
        id<MTLCommandBuffer> cb = c->close();
        {
            std::lock_guard<std::mutex> lock(listLock_);
            freeLists_.push_back(c);
        }
        if (scopeOpen) // a misuse: the list goes back unsubmitted and the caller is told
            fail(kLimitExceeded, "submit: a scope is still open (every beginScope needs its endScope); the list was not submitted", __FILE__, __LINE__);
        const uint64_t value = commit(cb, false, c->takeScopes(), true);
        c->submitted(value);
        throwFailure();
        return value;
    }
}

uint64_t DeviceImpl::presentDrawable(id<MTLDrawable> drawable, double atMediaTime, double afterMinimumDuration, void (^done)(void))
{
    @autoreleasepool {
        id<MTLCommandBuffer> cb = [queue_ commandBuffer];
        cb.label = @"present";
        if (done != nil)
            [cb addCompletedHandler:^(id<MTLCommandBuffer>) { done(); }];
        if (atMediaTime > 0.0)
            [cb presentDrawable:drawable atTime:atMediaTime];
        else if (afterMinimumDuration > 0.0)
            [cb presentDrawable:drawable afterMinimumDuration:afterMinimumDuration];
        else
            [cb presentDrawable:drawable];
        const uint64_t value = commit(cb, true);
        throwFailure();
        return value;
    }
}

void DeviceImpl::whenSubmittedDone(void (^done)(void))
{
    @autoreleasepool {
        id<MTLCommandBuffer> cb = [queue_ commandBuffer];
        cb.label = @"submitted done";
        [cb addCompletedHandler:^(id<MTLCommandBuffer>) { done(); }];
        commit(cb, true);
    }
}

uint64_t DeviceImpl::mark()
{
    @autoreleasepool {
        return commit([queue_ commandBuffer]); // an empty buffer that only signals: it runs after every buffer committed before it
    }
}

uint64_t DeviceImpl::completed() { return event_.signaledValue; }

double DeviceImpl::wait(uint64_t value)
{
    throwFailure();
    if (completed() >= value)
        return 0.0; // nothing to wait for: no residency work on this path (the submit thread calls wait() several times a picture)
    const auto t0 = std::chrono::steady_clock::now();
    // The thread is going to wait anyway: a batch of queued residency removals (up to kMaxRemovalsPerCommit, about 1 ms) is applied now, so memory is let go when the submits stop (D2047).
    residency_->commitIfChanged();
    // The parked objects released one at a time while the GPU is still short of the value: the thread would only wait here.
    retire_.releaseWhile([&] { return completed() < value; });
    // In slices: a command buffer that failed may never reach its signal, so the failure is looked at every 250 ms.
    while (completed() < value)
    {
        [event_ waitUntilSignaledValue:value timeoutMS:250];
        throwFailure();
    }
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void DeviceImpl::keepLastCommandBuffer()
{
    std::lock_guard<std::mutex> lock(queueLock_);
    probe_ = true;
}

uint32_t DeviceImpl::heapEntriesInUse() const
{
    return binding_ != nullptr ? binding_->liveEntries() : 0;
}

double DeviceImpl::lastGpuMs()
{
    id<MTLCommandBuffer> cb = nil;
    {
        std::lock_guard<std::mutex> lock(queueLock_);
        cb = lastCb_;
    }
    if (cb == nil)
        return -1.0;
    [cb waitUntilCompleted];
    return (cb.GPUEndTime - cb.GPUStartTime) * 1000.0;
}

} // namespace kamata::rhi::metal
