// rhi/metal/metal_impl.h -- the Metal backend's private types (K13 phase 2, slices A and B1: docs/status/k13/phase1.md). Written fresh for Kamata in Objective-C++ with ARC.
// Included by the backend's .mm files only: nothing outside rhi/metal sees a Metal type.
//
// What the backend holds: buffers, textures, copies, clears, fences (an MTLSharedEvent), timestamps and the retire queue (slice A); descriptor sets, compute pipelines and
// compute dispatches (slice B1, metal_binding.h); graphics pipelines, passes, state and draws (slice B2, metal_graphics.mm). What it refuses, with kUnsupportedAdapter ("not yet on
// Metal"): indirect execution (the slice after). Ray tracing it refuses for good (the Mac has none: the owner's decision of 2026-12-07): acceleration structures, setAccel, Caps::rayQuery false.
//
// Things a reader of gpu.h would not expect on Metal:
// - Debug layer: DeviceOptions::debug has no effect and debugLayerActive() is false. Metal's validation is the environment's, MTL_DEBUG_LAYER=1 (the GPU test is
//   run with it set); takeDebugMessages() is always empty.
// - Allocation: gpu.h says no command-list call allocates, but a clear, a timestamp and a scope here do (a pass descriptor, an NSString, a command-encoder object),
//   each inside its own @autoreleasepool. A pass reuses one MTLRenderPassDescriptor per list; a draw's Objective-C temporaries are in an @autoreleasepool.
// - Lifetime: a command buffer retains the resources its commands name (a copy's operands, a binding), so a resource used by a list lives until the list completes and the
//   retire queue only guards the C++ object. An argument buffer and the descriptor heap do not retain what they point at: a descriptor set keeps what its entries name alive
//   until the entry is replaced or the set is destroyed. What a shader reaches through the heap or a root buffer is resident because the device's residency set holds it
//   (metal_residency.h), whatever the encoder declares (nothing).
// - The argument buffer of a dispatch is written into a per-list upload ring (a Shared MTLBuffer of 64 KiB, doubled when a list outgrows it): the GPU reads it after the CPU
//   has moved on, so Device::begin() hands a list out again (with its ring) only once the fence of its last submission has passed.
//   Run with MTL_DEBUG_LAYER=1: Metal's own validation checks that what a dispatch reaches is resident (rhi_metal_compute_gpu does so at the gate).
// - Order (slice B3): Metal orders two encoders from the resources each names (a copy's operands, an attachment, a binding), and a resource reached through the heap is named by
//   neither, so the tracker has no edge between a writer and a reader that meet only there (B2's prototype without this lost depth read-backs and chained dispatches). One
//   MTLFence, the device's, is the chain: every encoder of every command buffer (copies, dispatches, passes, clears and timestamps) waits for it when it starts and updates it when
//   it ends, so the encoders run one after the other in commit order. The device is used from one submit thread (gpu.h), command buffers run in commit order, and the fence is
//   resolved by that order, so lists recorded on several threads and submitted in order are ordered as submitted. Metal's hazard tracking stays on as well (it is the default).
//   A render encoder waits before its vertex and fragment stages (a pass that clears and draws nothing has no vertex work to hold a vertex-only wait) and updates after its fragment stage. Inside one compute encoder (MTLDispatchTypeSerial) the dispatches are ordered by the encoder.
#pragma once

#import <Metal/Metal.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "rhi/gpu.h"
#include "rhi/metal/metal_binding.h"
#include "rhi/metal/metal_errors.h"
#include "rhi/metal/metal_root_signature.h"
#include "rhi/retire_queue.h"

namespace kamata::rhi::metal {

// What a command buffer's completion handler found, kept by a block that may run after the device is gone (hence shared).
struct FailureState
{
    std::mutex lock;
    std::string text;   // empty: nothing failed
    std::string report; // the loss report (the error and its encoders), for a lost device
    bool lost = false;
    bool outOfMemory = false;
    long code = 0;
};

// The bytes of a layout's bindings that make two layouts the same key (rhi/layout.h sameBindings).
std::string layoutKey(const Layout &l);

MTLPixelFormat pixelFormat(Format f);
bool formatSupports(id<MTLDevice> device, Format f, uint32_t formatUse);

class BufferImpl final : public Buffer
{
public:
    // Joins the device's residency set, and leaves it when destroyed (metal_residency.h: the caller retired it, so the GPU is past its last use).
    BufferImpl(const BufferDesc &d, id<MTLBuffer> b, std::shared_ptr<Residency> r) : buffer(b), residency_(std::move(r))
    {
        desc_ = d;
        if (d.mem != Memory::Gpu)
            mapped_ = static_cast<uint8_t *>(b.contents);
        residency_->add(buffer);
    }
    ~BufferImpl() override { residency_->remove(buffer); }
    id<MTLBuffer> buffer;

private:
    std::shared_ptr<Residency> residency_;
};

class TextureImpl final : public Texture
{
public:
    TextureImpl(const TextureDesc &d, id<MTLTexture> t, uint64_t bytes, std::shared_ptr<Residency> r) : texture(t), bytes_(bytes), residency_(std::move(r))
    {
        desc_ = d;
        residency_->add(texture);
    }
    // A texture the device did not make and does not hold: a swap chain's drawable (metal_swapchain.mm), which is only ever an attachment or a copy's operand, so it needs no residency. The swap chain
    // replaces `texture` with each frame's drawable; the wrapper object, and so the Texture pointer the caller holds, stays.
    TextureImpl(const TextureDesc &d, id<MTLTexture> t) : texture(t), bytes_(0)
    {
        desc_ = d;
    }
    ~TextureImpl() override
    {
        if (residency_)
            residency_->remove(texture);
    }
    uint64_t allocatedBytes() const override { return bytes_; }
    id<MTLTexture> texture;

private:
    uint64_t bytes_;
    std::shared_ptr<Residency> residency_;
};

class TimestampsImpl final : public TimestampSet
{
public:
    TimestampsImpl(id<MTLCounterSampleBuffer> s, uint32_t n) : samples(s) { count_ = n; }
    id<MTLCounterSampleBuffer> samples; // shared storage: resolved on the CPU by Device::readTimestamps once the GPU is done (metal_timestamps.mm)
};

// Scope timing (metal_scopes.mm). A list that has scopes stamps the end of a small copy pass at each scope's two boundaries (the pass waits for the fence chain, so it ends after everything before it
// has finished, and the next encoder waits for it): the scope's time is the difference of the two stamps. The stamps are one MTLCounterSampleBuffer per list in flight (`StampSet`, from the device's
// pool, free again once the completion handler has read it), and the completion handler turns them into ScopeTimes for Device::takeScopeTimes.
constexpr uint32_t kMaxScopeStamps = 2 * kMaxScopesPerList;

struct StampSet
{
    id<MTLCounterSampleBuffer> samples = nil;
    std::atomic<bool> busy{false}; // handed to a list that is open or in flight
};

struct ScopeRecord
{
    const char *name;
    uint32_t begin, end; // stamp indices
};

// What a submitted list's completion handler needs to make its scopes' times.
struct ScopeBatch
{
    std::shared_ptr<StampSet> stamps;
    std::vector<ScopeRecord> scopes;
    uint32_t stampCount = 0;
    // Set when the list is committed (DeviceImpl::addScopeHandler):
    id<MTLDevice> device = nil;
    uint64_t frequency = 0; // GPU ticks a second
    uint64_t fence = 0;     // the list's submission
    bool resolved = false;  // guarded by the sink's lock
};

// The batches in flight and the times made of those that finished, taken by Device::takeScopeTimes. Shared: a completion handler may run after the device is gone. A batch is resolved once, by
// whichever comes first: its command buffer's completion handler, or a takeScopeTimes that finds its fence passed (the event is signalled before the handler runs, and gpu.h says the times of a list
// the caller has waited for are there when it asks).
struct ScopeSink
{
    std::mutex lock;
    std::vector<std::shared_ptr<ScopeBatch>> pending;
    std::vector<ScopeTime> times;
};

// The queue-wide fence chain (the note at the top of this file). Every encoder of every command buffer waits on the device's one fence when it starts and updates it when it ends, so
// the encoders run one after the other in commit order. A render encoder waits before its vertex and fragment stages (a pass that clears and draws nothing has no vertex work to hold a vertex-only wait) and updates after its fragment stage.
inline void chainWait(id<MTLFence> f, id<MTLBlitCommandEncoder> e) { [e waitForFence:f]; }
inline void chainWait(id<MTLFence> f, id<MTLComputeCommandEncoder> e) { [e waitForFence:f]; }
// A render encoder with draws waits before its vertex stage (the fragment stage follows it); one that only clears has no vertex work, so it waits before both (endOnChain).
inline void chainWait(id<MTLFence> f, id<MTLRenderCommandEncoder> e, MTLRenderStages before) { [e waitForFence:f beforeStages:before]; }
inline void chainSignal(id<MTLFence> f, id<MTLBlitCommandEncoder> e) { [e updateFence:f]; }
inline void chainSignal(id<MTLFence> f, id<MTLComputeCommandEncoder> e) { [e updateFence:f]; }
inline void chainSignal(id<MTLFence> f, id<MTLRenderCommandEncoder> e) { [e updateFence:f afterStages:MTLRenderStageFragment]; }

class DeviceImpl;

class CommandListImpl final : public CommandList
{
public:
    explicit CommandListImpl(DeviceImpl &device) : device_(device) {}

    void open(id<MTLCommandBuffer> cb);
    // Ends the open encoder and returns the command buffer; the list is empty afterwards.
    id<MTLCommandBuffer> close();
    uint32_t openScopes() const { return scopeDepth_; }
    // The list's scopes with their stamps, for the completion handler of its submission (null when it has none); the list has none afterwards.
    std::shared_ptr<ScopeBatch> takeScopes();
    // The fence value of the list's last submission: the list, and with it its argument ring, is reused only once the GPU is past it (DeviceImpl::begin).
    void submitted(uint64_t fence) { lastFence_ = fence; }
    uint64_t lastFence() const { return lastFence_; }

    void use(Buffer *b, uint32_t usage) override;
    void use(Texture *t, uint32_t usage, int mip) override;
    void storageBarrier(Buffer *b) override;
    void bindLayout(const Layout &l) override;
    void setPipeline(Pipeline *p) override;
    void setConstants(uint8_t reg, const void *data, uint32_t words, uint32_t firstWord) override;
    void setBuffer(uint8_t reg, Buffer *b, uint64_t offset, bool writable) override;
    void beginPass(const PassDesc &p) override;
    void endPass() override;
    void clearColor(Texture *t, const float rgba[4]) override;
    void clearDepthStencil(Texture *t, float depth, uint8_t stencil) override;
    void setViewport(const Viewport &v) override;
    void setScissor(const Rect &r) override;
    void setStencilRef(uint8_t ref) override;
    void setBlendFactor(float value) override;
    void setVertexBuffers(uint32_t firstSlot, const VertexBinding *b, uint32_t n) override;
    void setIndexBuffer(Buffer *b, uint64_t offset, uint32_t bytes) override;
    void drawIndexed(uint32_t indexCount, uint32_t firstIndex, int32_t baseVertex, uint32_t instanceCount, uint32_t firstInstance) override;
    void draw(uint32_t vertexCount, uint32_t firstVertex, uint32_t instanceCount, uint32_t firstInstance) override;
    void dispatch(uint32_t x, uint32_t y, uint32_t z) override;
    void buildAccel(AccelStruct *a, bool update) override;
    void accelBarrier(AccelStruct *a) override;
    void queryCompactedSize(AccelStruct *a) override;
    void compactAccel(AccelStruct *dst, AccelStruct *src) override;
    void executeIndirect(IndirectSignature *sig, uint32_t maxCount, Buffer *args, uint64_t offset) override;
    void copyBuffer(Buffer *dst, uint64_t dstOffset, Buffer *src, uint64_t srcOffset, uint64_t bytes) override;
    void copyBufferToTexture(Texture *dst, uint32_t mip, Buffer *src, const SubresourceLayout &at, uint32_t dstX, uint32_t dstY) override;
    void copyTexture(Texture *dst, uint32_t dstX, uint32_t dstY, Texture *src, const Rect *srcBox) override;
    void copyTextureToBuffer(Buffer *dst, const SubresourceLayout &at, Texture *src, uint32_t mip) override;
    void timestamp(TimestampSet *s, uint32_t index) override;
    void resolveTimestamps(TimestampSet *s, uint32_t first, uint32_t count) override;
    void beginScope(const char *name) override;
    void endScope() override;

private:
    // One kind of binding, compute or graphics (each keeps its own current layout, as gpu.h has it). The shadow is the top-level argument buffer as the bound layout lays it out;
    // a dispatch or a draw copies it into the ring when anything changed since the last copy bound to the open encoder of the kind.
    struct Binding
    {
        std::shared_ptr<const RootSignature> root;
        std::vector<uint8_t> shadow;
        bool dirty = true;
        void clear()
        {
            root.reset();
            shadow.clear();
            dirty = true;
        }
    };
    // What a vertex slot holds (setVertexBuffers).
    struct VertexSlot
    {
        id<MTLBuffer> buffer = nil;
        uint64_t offset = 0;
        uint32_t stride = 0;
    };

    id<MTLBlitCommandEncoder> blit();
    id<MTLComputeCommandEncoder> compute();
    id<MTLRenderCommandEncoder> render();
    void endEncoder();
    void endOnChain(id<MTLRenderCommandEncoder> e); // a clear's encoder: it has no commands, so it only waits and updates the chain
    const Param &rootParam(uint8_t reg, ParamKind kind, const char *call) const; // the active layout's parameter, or a misuse
    void flushArguments(bool graphics);
    uint8_t *ringAlloc(uint32_t bytes, uint32_t &offset);
    BindingModel &binding(const char *call) const; // the device's binding model, or kUnsupportedAdapter when the build has none
    bool prepareDraw(const char *call);            // opens the encoder if the pass was interrupted, applies what changed; false: the scissor is empty, nothing to draw
    void applyRenderState();

    DeviceImpl &device_;
    id<MTLCommandBuffer> cb_ = nil;
    id<MTLBlitCommandEncoder> blit_ = nil;         // the open copy encoder: consecutive copies share one
    id<MTLComputeCommandEncoder> compute_ = nil;   // the open compute encoder: consecutive dispatches share one
    id<MTLRenderCommandEncoder> render_ = nil;     // the open render encoder: a pass, or the rest of one that a copy, a dispatch or a scope interrupted
    uint32_t scopeDepth_ = 0, scopeCount_ = 0;
    std::shared_ptr<ScopeBatch> scopes_;           // the list's timed scopes (metal_scopes.mm); null until the first
    uint32_t stampCount_ = 0;                      // the stamps the list has taken from its set
    std::vector<uint32_t> openScopeRecords_;       // indices into scopes_->scopes of the scopes that are open
    void stampScope(uint32_t stamp);               // the empty copy pass whose end is stamped

    Binding bindings_[2];                          // [0] compute, [1] graphics
    Binding *active_ = nullptr;                    // the kind the last bindLayout or setPipeline named: where setConstants and setBuffer go
    id<MTLBuffer> ring_ = nil;
    uint64_t ringOffset_ = 0, ringBytes_ = 0, lastFence_ = 0;

    // Compute state.
    id<MTLComputePipelineState> pipeline_ = nil, encoderPipeline_ = nil;
    MTLSize threadgroup_ = {0, 0, 0};

    // Graphics state: all of it survives endPass and is set again on each new encoder (gpu.h; Metal's encoder state is lost with the encoder).
    GraphicsPipelineImpl::Fixed gfx_;              // the pipeline last set
    bool gfxSet_ = false;
    VertexSlot vertex_[kMaxVertexSlots];
    id<MTLBuffer> index_ = nil;
    uint64_t indexOffset_ = 0, indexBytes_ = 0;
    Viewport viewport_ = {};
    Rect scissor_ = {};
    bool viewportSet_ = false, scissorSet_ = false, blendSet_ = false;
    uint8_t stencilRef_ = 0;
    float blendFactor_ = 0.0f;
    // What the open encoder lacks of the state above.
    bool pipelineDirty_ = true, vertexDirty_ = true, viewportDirty_ = true, scissorDirty_ = true, stencilDirty_ = true, blendDirty_ = true;
    // The pass: kept after the encoder closes so that a draw after a copy continues it (the continuation loads what the pass drew).
    PassDesc pass_;
    bool passOpen_ = false, passResumed_ = false, formatsChecked_ = false, scissorEmpty_ = false;
    uint32_t passWidth_ = 0, passHeight_ = 0;
    MTLRenderPassDescriptor *passDescriptor_ = nil; // one per list, filled again for each encoder
};

class DeviceImpl final : public Device
{
public:
    DeviceImpl(const DeviceOptions &o, id<MTLDevice> device);
    ~DeviceImpl() override;

    Backend backend() const override { return Backend::Metal; }
    const Caps &caps() const override { return caps_; }
    std::string adapterName() const override;
    MemoryInfo memoryInfo() override;
    bool supports(Format f, uint32_t formatUse) const override;

    std::shared_ptr<Buffer> createBuffer(const BufferDesc &d, const void *init, uint64_t initBytes) override;
    std::shared_ptr<Texture> createTexture(const TextureDesc &d) override;
    uint64_t textureBytes(const TextureDesc &d) const override;
    std::shared_ptr<DescriptorSet> createDescriptorSet(uint32_t count, const char *name) override;
    std::shared_ptr<TimestampSet> createTimestamps(uint32_t count) override;
    std::shared_ptr<AccelStruct> createBlas(const BlasDesc &d) override;
    std::shared_ptr<AccelStruct> createTlas(const TlasDesc &d) override;
    std::shared_ptr<AccelStruct> createCompactedBlas(const AccelStruct &built) override;
    TemporalUpscaler *upscaler(UpscalerKind kind, std::string &why) override;
    void readTimestamps(TimestampSet &s, uint32_t first, uint32_t count, uint64_t *out) override;
    SubresourceLayout copyLayout(Format f, uint32_t w, uint32_t h, uint64_t baseOffset) const override;
    void copyLayoutChain(Format f, uint32_t w, uint32_t h, uint32_t levels, uint64_t baseOffset, SubresourceLayout *out) const override;

    std::shared_ptr<Pipeline> computePipeline(const Layout &l, const ShaderRef &cs) override;
    std::shared_ptr<Pipeline> graphicsPipeline(const GraphicsDesc &d) override;
    std::shared_ptr<IndirectSignature> indirectSignature(const Layout &l, uint8_t constantsReg, uint32_t words) override;

    CommandList *begin() override;
    uint64_t submit(CommandList *cl) override;
    uint64_t mark() override;
    uint64_t completed() override;
    double wait(uint64_t value) override;
    void takeScopeTimes(std::vector<ScopeTime> &out) override;
    void retire(std::shared_ptr<Object> o, uint64_t afterFence) override { retire_.retire(std::move(o), afterFence); }
    RetireStats retireStats() override { return retire_.stats(); }
    bool debugLayerActive() const override { return false; }
    std::vector<DebugMessage> takeDebugMessages() override { return {}; }
    long removedReason() override;
    bool removeDevice() override { return false; }

    id<MTLDevice> device() const { return device_; }
    // The swap chain's present (metal_swapchain.mm): `drawable` is presented by a command buffer of its own, committed after every command buffer submitted so far and waiting for the last of
    // them on the device's event, so the picture is on the screen only once the commands that drew it have finished. Returns the fence value of that command buffer.
    // `atMediaTime` (CACurrentMediaTime's seconds; 0: none) is the earliest the display may show it (presentDrawable:atTime:); `afterMinimumDuration` (seconds; 0: none, ignored with a time) shows it that long after the previous drawable was shown (presentDrawable:afterMinimumDuration:). `done` (may be null) runs on a Metal queue thread when that command buffer has completed, which is
    // after everything committed before it has: the frame's GPU work is over (the picture itself may not be on the glass yet).
    uint64_t presentDrawable(id<MTLDrawable> drawable, double atMediaTime = 0.0, double afterMinimumDuration = 0.0, void (^done)(void) = nil);
    // Per-pass stamp scopes (metal_scopes.mm): on when DeviceOptions::passTimings asks for them (a run that reads each pass: the frame log, the tools).
    bool passTimes() const { return passStamps_; }
    // TEST-ONLY (metal_test_hooks.h; accepted debt D2050): the drawable's presented handlers do their work this many milliseconds late, as a compositor that shows a held picture late would have them.
    void setTestPresentedHoldMs(uint32_t ms) { testPresentedHoldMs_.store(ms, std::memory_order_relaxed); }
    uint32_t testPresentedHoldMs() const { return testPresentedHoldMs_.load(std::memory_order_relaxed); }
    // A stamp set for a list's scopes (null when this GPU cannot stamp): from the pool, marked busy until the completion handler has read it.
    std::shared_ptr<StampSet> acquireStamps();
    // `done` runs when every command buffer committed so far has completed (a command buffer of its own that only signals, with `done` as its completion handler, on a Metal queue thread).
    void whenSubmittedDone(void (^done)(void));
    id<MTLBuffer> scratch() const { return scratch_; }
    id<MTLFence> chain() const { return chain_; }
    BindingModel *bindingModel() const { return binding_.get(); }

    // The seam of rhi/metal/metal_test_hooks.h (a test-only library calls these; the shipped program never does).
    void keepLastCommandBuffer();
    double lastGpuMs(); // waits for the last submitted command buffer; -1 when none is kept
    void noteEncoder() { encoders_.fetch_add(1, std::memory_order_relaxed); } // every command encoder a list opens (render, compute, blit): a frame's pass count is the difference over it
    uint64_t encodersOpened() const { return encoders_.load(std::memory_order_relaxed); }
    size_t pendingResidencyRemovals() const { return residency_->pendingRemovals(); } // removals queued in the residency set and not yet committed (D2047)
    uint32_t heapEntriesInUse() const; // the descriptor heap's live entries (the sum of the sets' sizes); 0 when this build has no Metal Shader Converter

private:
    // Commits `cb` with a signal of the next fence value after it; returns the value. `afterSubmitted`: the buffer first waits on the event for the last value already given (everything committed before it).
    uint64_t commit(id<MTLCommandBuffer> cb, bool afterSubmitted = false, std::shared_ptr<ScopeBatch> scopes = nullptr, bool isList = false);
    void addListEndHandler(id<MTLCommandBuffer> cb, uint64_t fence); // metal_scopes.mm: the list's own GPU end, for a list with no stamps
    void addScopeHandler(id<MTLCommandBuffer> cb, std::shared_ptr<ScopeBatch> scopes, uint64_t fence); // metal_scopes.mm
    void throwFailure(); // rethrows what a finished command buffer reported, as rhi::Error
    uint64_t textureBytesOf(MTLTextureDescriptor *d) const;
    MTLTextureDescriptor *textureDescriptor(const TextureDesc &d) const;

    id<MTLDevice> device_;
    id<MTLCommandQueue> queue_;
    id<MTLSharedEvent> event_;
    id<MTLFence> chain_; // the queue-wide fence chain
    std::shared_ptr<Residency> residency_; // every buffer and texture the device makes (metal_residency.h)
    id<MTLBuffer> scratch_; // what a timestamp's empty copy pass writes, so the pass is not elided
    std::mutex queueLock_;  // the fence value and the commit that signals it stay in order
    std::atomic<uint64_t> encoders_{0};
    const bool passStamps_;   // DeviceOptions::passTimings
    std::atomic<uint32_t> testPresentedHoldMs_{0}; // test-only (D2050)
    bool probe_ = false;      // keepLastCommandBuffer(): hold the last command buffer for the test hooks (metal_test_hooks.h); off by default
    id<MTLCommandBuffer> lastCb_ = nil; // guarded by queueLock_
    uint64_t fenceValue_ = 0;
    std::shared_ptr<FailureState> failure_ = std::make_shared<FailureState>();
    std::shared_ptr<BindingModel> binding_; // null when this build has no Metal Shader Converter
    Caps caps_;
    bool timestampsSupported_ = false;
    id<MTLCounterSet> timestampSet_ = nil;
    RetireQueue retire_;
    std::shared_ptr<ScopeSink> scopeSink_ = std::make_shared<ScopeSink>();
    std::mutex stampLock_;
    std::vector<std::shared_ptr<StampSet>> stampPool_;
    std::mutex listLock_;
    std::vector<std::unique_ptr<CommandListImpl>> lists_;
    std::vector<CommandListImpl *> freeLists_;
};

// The calibration of the GPU's timestamp clock: ticks a second (0: the device cannot be calibrated).
uint64_t gpuTimestampFrequency(id<MTLDevice> device);

} // namespace kamata::rhi::metal
