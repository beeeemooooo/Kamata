// rhi/metal/metal_swapchain.mm -- the swap chain on a CAMetalLayer (K13 phase 3, slice 12; see rhi/present/swapchain.h and docs/status/k13/phase1.md). Reworked after the architecture review of PR #626,
// with Fukami 1.0's Metal present path (local/fukami-ref/metal_device.cpp, present_pacer.h) as the reference for what pacing a window needs on this system. Kamata's own code, not a copy.
//
// The window. `SwapchainDesc::nativeWindow` is the CAMetalLayer the host's window made (host/live/window.cpp: SDL_Metal_CreateView and SDL_Metal_GetLayer). The swap chain keeps the layer
// (a strong reference) and sets its device, pixel format, size, drawable count and framebuffer flags; it never makes or shows a window.
//
// The pixel format is RGBA8Unorm, as the RHI's contract says: the layer takes it (observed on the Apple M3 Pro, macOS 26), so the pipelines' render-target format and a readback's byte order
// are the D3D12 swap chain's. framebufferOnly is off, because the contract says "render target and copy source" (a frame is read back with render::readTexture); a layer whose drawables
// are framebuffer-only is a little cheaper for the compositor, and a swap chain that is never read back could have it back (not measured).
//
// The frame. waitForFrame takes one of `maxLatency` permits and then the layer's next drawable. A permit comes back when the GPU has finished the frame it was taken for: in the completed handler of the
// present's command buffer, which runs after every command the frame submitted (the buffer waits for them on the device's event). So the CPU is at most `maxLatency` frames ahead of the GPU's end of a frame;
// it is NOT held until the picture is on the glass. (The first version returned the permit from the drawable's presented handler, "as the waitable object of DXGI does": it does not. DXGI's waitable object
// is signalled when the frame is handed to the compositor for display, a good while before it is on the glass. Held to the glass, a 120 Hz window could not make more than about 35 pictures a second:
// every picture waited for the last one's flip, then spent its own CPU and GPU time, and so missed the next flip.) Fukami 1.0 had no permit at all and let `nextDrawable` (at most `maximumDrawableCount`
// frames) be the back-pressure; the permit is kept here because `--frame-latency` is part of the RHI's contract (maxLatency 1 means one frame ahead, which a drawable pool of 3 would not give).
// The drawable pool (maximumDrawableCount 2 or 3; `bufferCount` 4 is clamped to 3) is the second limit.
// waitForFrame(timeoutMs) bounds the permit's wait; the drawable that follows is asked for with the layer's own one-second timeout (allowsNextDrawableTimeout), so a call can exceed `timeoutMs` by that
// second when no drawable frees up (review N1). It is not skipped when the budget is spent: the frame would then have nowhere to draw.
//
// backBuffer(). One wrapper Texture per slot (`bufferCount` of them), and the pointer of a slot stays until resize, as gpu.h says: waitForFrame puts the frame's drawable texture into the current slot's
// wrapper (TextureImpl::texture), present() moves to the next slot. The wrapper is not in the device's residency set: a drawable is only ever an attachment or a copy's operand, never reached through the
// descriptor heap (the presenter draws into it with a pass and copies out of it; a shader that sampled it would need membership, and the usage flags the wrapper has, render target and copy source, say it is not one).
// When no drawable can be had (nextDrawable returned nil after its second, the layer has no size, or the window is not shown) the slot holds a texture of the swap chain's own, so a frame that is drawn goes
// nowhere and present() says Occluded.
//
// The drawable's size. The host's view (SDL's) writes `drawableSize` when the window is resized or moves to another display (Fukami's metal_device.cpp:399-402 met the same). Before every `nextDrawable`
// the swap chain sets the size back to its own when they differ, so a drawable of another size never reaches a frame; the layer's contents stretch to the view. A real resize is `resize()`'s.
//
// present(mode). `displaySyncEnabled` stays YES whatever the mode: a window is composited, so the display takes a picture at a refresh anyway, and NO only risks tearing in a full-screen window and
// loses the layer's own queue. (The first version set NO for NoSync, the own-clock pacings.) `tearingAvailable()` is false (there is no tearing flag on macOS) and Tearing is refused as on a D3D12 system with
// no tearing. The present is a command buffer of the device committed after everything submitted (DeviceImpl::presentDrawable), ordered on its one event as every submit is.
// Timed presents. The presenter says, per picture, the display time it plans it for (`PresentPlan`, on the steady clock): for a display-timed picture the refresh of the display link's grid after the next one (the
// picture is not ready for the one the compositor is preparing; measured, docs/BASELINES.md K13 re-review item 1: it is not the `--latency` prediction, which would hold the picture two periods more), for one on the program's own clock the slot of its timeline. Two cases, told apart by the mode:
//  * Sync (display-timed): `presentDrawable:atTime:` with that time minus half a period, and never sooner than half a millisecond after the call. Metal shows a picture at the first refresh at or after the time, so a
//    time on the refresh itself falls a period late half the time (the grid is an estimate); half a period before it the picture is shown at that refresh whichever way the estimate errs. The time must be in the
//    future: a present with no time, or one that is already late, is "show at once", and a picture not shown yet is then REPLACED by the next such present (measured on the 120 Hz window at 1080p: 6.9 % of the
//    pictures, 75 of 1200, were never shown, presentedTime 0, whether the times were left out or were a few milliseconds ahead of the call; with the predicted time of a refresh and a period in front, none were).
//    A picture the system holds back is shown after the ones queued before it whatever its time: the drawable pool (3) is the queue, and a picture is shown about 3 refreshes after it is presented (measured).
//  * NoSync (the program's own clock: `--rate`, the rate ladder's lower levels, the fallback pacing): the slots have a phase of their own, so a time would sit on a refresh edge now and then; the picture is presented
//    `afterMinimumDuration` the last slot's spacing less half a period (the shortest spacing of the last 16, so a stalled slot jump is not waited for): the previous picture is shown at least that long. At a
//    ladder level that is a whole number of refreshes (60 on 120 Hz: two) this keeps the pictures a whole number of refreshes apart whatever their phase (measured: `--rate 60`, 100 % of the gaps two refreshes).
// A plan more than 100 ms ahead is not used (it is nonsense).
// Fukami's own grid (`BridgePacer::plan`: now + 2 ms, one period after the last, creeping 2 us earlier, re-anchored on a gap) is not used: its game made a field per 1001/60000 s on a clock of its own, and
// had to lay an even grid on the display itself; Kamata's presenter already plans each picture on the display's refreshes (or on a timeline of its own), and passes that plan.
// Without a plan (a test, a tool) the present is untimed, shown at the first refresh after the GPU is done. Metal has no resource states, so the "present from the render-target state is refused"
// check of the D3D12 swap chain has nothing to look at here (use() is a no-op on this backend).
//
// shownAt. The drawable's presented handler stores `presentedTime` (CACurrentMediaTime's clock) moved to the steady clock in a ring of the last 256 pictures, keyed by the picture's number: 0 until the handler
// ran, -1 when the system did not show it (presentedTime 0).
//
// Occluded. The system shows nothing of a window that is minimised, hidden or on another space, and a layer nobody sees is still paced at the display's rate by its drawable pool (observed: 60 frames in
// 499 ms at 120 Hz in rhi_swapchain_gpu; a hidden run at 240 pictures a second lost every one). So while nothing is shown the swap chain stops asking for drawables and draws into a texture of its own (the
// pictures are still made: a readback of the back buffer works); the permit returns when the GPU has finished the frame (a command buffer that only signals); one frame in 250 ms is presented as a probe
// so a window that is shown again is found within that. "Nothing is shown" is decided by (review S1) the window's own word, `NSWindow.occlusionState` (read on the main thread, which is the submit thread of
// the live host; elsewhere the count is all there is), or by three presents in a row that the system did not show (presentedTime 0): never by a single dropped drawable, which a visible window loses now and then.
// VRR: with `displaySyncEnabled` a ProMotion panel follows the display's own adaptive rate (up to its maximum); the swap chain gives no way to ask for another, and `displayTiming()` reports the panel's top
// rate as its period.
//
// displayTiming(). A CADisplayLink of the layer's screen (metal_display_clock.mm) with the grid on the steady clock. The screen is looked at on every call (the submit thread is the main thread in the live host,
// where AppKit may be asked): when the window has moved to another screen the link is made again for that one (review S4). Off the main thread the first screen stays.
#include "rhi/present/swapchain.h"

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

#include "rhi/metal/metal_display_clock.h"
#include "rhi/metal/metal_impl.h"
#include "rhi/metal/metal_spacings.h"

namespace kamata::rhi::metal {
namespace {

[[noreturn]] void refuse(const char *what) { fail(kLimitExceeded, what, __FILE__, __LINE__); }

// The frames' permits and what the system said of the presents, shared with the completed and presented handlers (which may run after the swap chain is gone).
struct FrameGate
{
    std::mutex lock;
    std::condition_variable changed;
    uint32_t free = 0;
    std::atomic<uint32_t> unshownRun{0}; // presents in a row that the system did not show (presentedTime 0); a shown one clears it

    bool take(uint32_t timeoutMs)
    {
        std::unique_lock<std::mutex> l(lock);
        if (!changed.wait_for(l, std::chrono::milliseconds(timeoutMs), [&] { return free > 0; }))
            return false;
        --free;
        return true;
    }
    void give()
    {
        {
            std::lock_guard<std::mutex> l(lock);
            ++free;
        }
        changed.notify_one();
    }
};

// When the system showed each of the last pictures, by picture number (swapchain.h, shownAt).
struct ShownRing
{
    static constexpr uint32_t kSize = 256;
    struct Entry
    {
        std::atomic<uint64_t> picture{UINT64_MAX};
        std::atomic<int64_t> ns{0};
    };
    std::array<Entry, kSize> entries;

    void expect(uint64_t picture)
    {
        Entry &e = entries[picture % kSize];
        e.ns.store(0, std::memory_order_relaxed);
        e.picture.store(picture, std::memory_order_release);
    }
    void tell(uint64_t picture, int64_t ns)
    {
        Entry &e = entries[picture % kSize];
        if (e.picture.load(std::memory_order_acquire) == picture)
            e.ns.store(ns, std::memory_order_release);
    }
    int64_t ask(uint64_t picture) const
    {
        const Entry &e = entries[picture % kSize];
        return e.picture.load(std::memory_order_acquire) == picture ? e.ns.load(std::memory_order_acquire) : 0;
    }
};

constexpr uint32_t kUnshownBeforeHidden = 3;   // presents in a row the system did not show before the window counts as not shown (review S1)
constexpr int64_t kProbeEveryNs = 250'000'000; // one frame in this is presented while nothing is shown
constexpr double kLongestTarget = 0.1;         // seconds: a planned time further ahead than this is not used
constexpr double kLeast = 0.0005;              // seconds: a Sync present is never asked for sooner than this after the call

class MetalSwapchain final : public Swapchain
{
public:
    MetalSwapchain(DeviceImpl &device, const SwapchainDesc &d);
    ~MetalSwapchain() override;

    uint32_t width() const override { return width_; }
    uint32_t height() const override { return height_; }
    bool tearingAvailable() const override { return false; }
    bool waitForFrame(uint32_t timeoutMs) override;
    Texture *backBuffer() override;
    PresentStatus present(PresentMode mode, const PresentPlan *plan) override;
    void resize(uint32_t w, uint32_t h) override;
    DisplayTiming displayTiming() override;
    PictureShown shownAt(uint64_t picture) override;

private:
    void makeSlots();
    void acquireDrawable();
    bool wantsDrawable();
    bool windowHidden() const;
    bool nothingShown() const { return gate_->unshownRun.load(std::memory_order_relaxed) >= kUnshownBeforeHidden || windowHidden(); }
    // The CACurrentMediaTime seconds a Sync present waits for, or 0 (untimed); for a NoSync present `minimumDuration` is set instead.
    double presentTarget(PresentMode mode, int64_t displayNs, double &minimumDuration);
    void noteSpacing(PresentMode mode, const PresentPlan *plan);

    DeviceImpl &device_;
    CAMetalLayer *layer_;
    NSView *view_ = nil; // the layer's view (SDL's), for the window's occlusion state; nil for a bare layer
    uint32_t count_, latency_;
    uint32_t width_ = 0, height_ = 0;
    std::vector<std::shared_ptr<TextureImpl>> slots_;
    uint32_t current_ = 0;
    id<CAMetalDrawable> drawable_ = nil; // the frame's, or nil (none yet, or none to be had)
    id<MTLTexture> spare_ = nil;         // the slot's texture when there is no drawable
    bool holdsPermit_ = false;           // waitForFrame took one for the frame in hand
    int64_t lastProbeNs_ = 0;            // steady ns of the last frame presented while nothing was shown
    uint64_t presents_ = 0;
    uint64_t lastPicture_ = 0;
    int64_t lastDisplayNs_ = 0;
    Spacings spacings_;           // between the planned times of consecutive pictures (NoSync's wait)
    PresentMode spacingMode_ = PresentMode::Sync;
    int64_t spacingPeriodNs_ = 0; // the display's period the spacings were taken at
    std::shared_ptr<FrameGate> gate_ = std::make_shared<FrameGate>();
    std::shared_ptr<ShownRing> shown_ = std::make_shared<ShownRing>();
    std::unique_ptr<DisplayClock> clock_;
};

MetalSwapchain::MetalSwapchain(DeviceImpl &device, const SwapchainDesc &d) : device_(device), count_(d.bufferCount), latency_(d.maxLatency)
{
    @autoreleasepool {
        id layer = (__bridge id)d.nativeWindow;
        if (d.nativeWindow == nullptr || ![layer isKindOfClass:[CAMetalLayer class]])
            refuse("Swapchain::create: nativeWindow is not a CAMetalLayer");
        if (count_ < 2 || count_ > 4)
            refuse("Swapchain::create: bufferCount is 2 to 4");
        if (latency_ < 1 || latency_ > count_)
            refuse("Swapchain::create: maxLatency is 1 to bufferCount");
        layer_ = layer;
        if ([layer_.delegate isKindOfClass:[NSView class]])
            view_ = static_cast<NSView *>(layer_.delegate);
        const CGSize now = layer_.drawableSize;
        width_ = d.width ? d.width : uint32_t(now.width);
        height_ = d.height ? d.height : uint32_t(now.height);
        if (width_ == 0 || height_ == 0)
            refuse("Swapchain::create: the size is 0 (give one, the layer has none)");
        layer_.device = device_.device();
        layer_.pixelFormat = MTLPixelFormatRGBA8Unorm;
        layer_.framebufferOnly = NO; // the contract says copy source: a frame is read back
        layer_.opaque = YES;
        layer_.maximumDrawableCount = count_ > 3 ? 3 : count_; // Metal's pool is 2 or 3
        layer_.allowsNextDrawableTimeout = YES;                 // nil after a second, not a stall for good
        layer_.displaySyncEnabled = YES;
        layer_.drawableSize = CGSizeMake(width_, height_);
        gate_->free = latency_;
        makeSlots();
    }
}

MetalSwapchain::~MetalSwapchain()
{
    device_.wait(device_.mark()); // the GPU is done with the drawables before they go
    slots_.clear();
    clock_.reset();
}

void MetalSwapchain::makeSlots()
{
    slots_.clear();
    TextureDesc td;
    td.fmt = Format::RGBA8Unorm;
    td.w = width_;
    td.h = height_;
    td.usage = UseRenderTarget | UseCopySrc;
    td.name = "swap chain buffer";
    MTLTextureDescriptor *sd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:width_ height:height_ mipmapped:NO];
    sd.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    sd.storageMode = MTLStorageModePrivate;
    spare_ = [device_.device() newTextureWithDescriptor:sd];
    spare_.label = @"swap chain, no drawable";
    for (uint32_t i = 0; i < count_; ++i)
        slots_.push_back(std::make_shared<TextureImpl>(td, spare_));
    current_ = 0;
    drawable_ = nil;
}

// The window's own word that nothing of it is on a screen (minimised, hidden, another space, fully covered). Only the main thread may ask AppKit; elsewhere, or for a bare layer, the answer is "not known: shown".
bool MetalSwapchain::windowHidden() const
{
    if (view_ == nil || ![NSThread isMainThread])
        return false;
    NSWindow *window = view_.window;
    return window == nil || (window.occlusionState & NSWindowOcclusionStateVisible) == 0 || view_.hiddenOrHasHiddenAncestor;
}

void MetalSwapchain::acquireDrawable()
{
    @autoreleasepool {
        // The host's view writes drawableSize when the window changes size or screen: the swap chain keeps the size it was made at (review S2).
        const CGSize size = layer_.drawableSize;
        if (uint32_t(size.width) != width_ || uint32_t(size.height) != height_)
            layer_.drawableSize = CGSizeMake(width_, height_);
        drawable_ = [layer_ nextDrawable];
        slots_[current_]->texture = drawable_ != nil ? drawable_.texture : spare_;
    }
}

bool MetalSwapchain::waitForFrame(uint32_t timeoutMs)
{
    if (!holdsPermit_) {
        if (!gate_->take(timeoutMs))
            return false;
        holdsPermit_ = true;
    }
    if (drawable_ == nil && wantsDrawable())
        acquireDrawable();
    return true;
}

// Whether this frame asks the layer for a drawable: always while the window is shown, and one frame in 250 ms while it is not (the probe).
bool MetalSwapchain::wantsDrawable()
{
    if (!nothingShown())
        return true;
    const int64_t now = steadyNs();
    if (now - lastProbeNs_ < kProbeEveryNs)
        return false;
    lastProbeNs_ = now;
    return true;
}

Texture *MetalSwapchain::backBuffer()
{
    if (!holdsPermit_ && drawable_ == nil && slots_[current_]->texture == spare_ && wantsDrawable())
        acquireDrawable(); // a frame that was not waited for (or whose wait timed out) is drawn all the same: into the drawable if one can be had
    return slots_[current_].get();
}

// The spacing between this picture's planned time and the last one's, when the pictures are consecutive. The spacings belong to one present mode and one display period: another of either, or a picture
// with no plan (the chain of plans is broken), starts them afresh (review item 3); a change of rate within them is Spacings' own.
void MetalSwapchain::noteSpacing(PresentMode mode, const PresentPlan *plan)
{
    const int64_t period = clock_ ? clock_->timing().refreshPeriodNs : 0;
    const int64_t drift = period > spacingPeriodNs_ ? period - spacingPeriodNs_ : spacingPeriodNs_ - period;
    if (mode != spacingMode_ || drift * 20 > spacingPeriodNs_) // (the link's period wobbles by a few ns: a change is 5 %)
    {
        spacings_.clear();
        lastDisplayNs_ = 0;
        spacingMode_ = mode;
        spacingPeriodNs_ = period;
    }
    if (plan == nullptr || plan->displayNs <= 0)
    {
        spacings_.clear();
        lastDisplayNs_ = 0;
        return;
    }
    if (lastDisplayNs_ > 0 && plan->picture == lastPicture_ + 1 && plan->displayNs > lastDisplayNs_)
        spacings_.add(plan->displayNs - lastDisplayNs_);
    lastDisplayNs_ = plan->displayNs;
    lastPicture_ = plan->picture;
}

double MetalSwapchain::presentTarget(PresentMode mode, int64_t displayNs, double &minimumDuration)
{
    minimumDuration = 0.0;
    if (displayNs <= 0 || !clock_)
        return 0.0; // no plan, or no period to place it by (the display link has not been asked for: the presenter is on its own timeline)
    const DisplayTiming timing = clock_->timing();
    if (!timing.valid)
        return 0.0;
    const double half = 0.5 * double(timing.refreshPeriodNs) * 1e-9;
    if (mode == PresentMode::Sync)
    {
        // Never "now or earlier": a present with no time is shown at the first refresh and replaces a queued one that was not shown yet (mailbox: measured, 6 % of the pictures of a 120 Hz window were
        // dropped that way with times of the order of the present call), while a picture that has a time in the future is kept for it. A plan that is already late is held for half a millisecond.
        const double now = double(uptimeNs()) * 1e-9;
        const double target = std::max(double(displayNs - steadyMinusUptimeNs()) * 1e-9 - half, now + kLeast);
        return target < now + kLongestTarget ? target : 0.0;
    }
    // NoSync: the slot spacing, the shortest of the last 16 (a slot jump after a stall is not a spacing to wait for). A spacing of one display period is timed too (half a period: `wanted` > 0).
    if (spacings_.empty())
        return 0.0;
    const double wanted = double(spacings_.shortest()) * 1e-9 - half;
    if (wanted > 0.0 && wanted < kLongestTarget)
        minimumDuration = wanted;
    return 0.0;
}

PictureShown MetalSwapchain::shownAt(uint64_t picture)
{
    const int64_t ns = shown_->ask(picture);
    PictureShown s;
    s.state = ns == 0 ? PictureShown::State::Pending : ns < 0 ? PictureShown::State::NotShown : PictureShown::State::Shown;
    s.ns = ns > 0 ? ns : 0;
    return s;
}

PresentStatus MetalSwapchain::present(PresentMode mode, const PresentPlan *plan)
{
    if (mode == PresentMode::Tearing)
        refuse("Swapchain::present: Tearing needs tearingAvailable()");
    const bool hidden = nothingShown();
    id<CAMetalDrawable> drawable = drawable_;
    const bool permit = holdsPermit_;
    const uint64_t picture = plan != nullptr ? plan->picture : presents_;
    holdsPermit_ = false;
    drawable_ = nil;
    slots_[current_]->texture = spare_; // until the slot's next frame
    current_ = (current_ + 1) % count_;
    noteSpacing(mode, plan);
    ++presents_;
    shown_->expect(picture);
    if (drawable == nil) { // nothing to present: the frame is over when the GPU has finished it
        shown_->tell(picture, -1);
        if (permit) {
            std::shared_ptr<FrameGate> gate = gate_;
            device_.whenSubmittedDone(^{ gate->give(); });
        }
        return PresentStatus::Occluded;
    }
    double minimumDuration = 0.0;
    const double target = presentTarget(mode, plan != nullptr ? plan->displayNs : 0, minimumDuration);
    std::shared_ptr<FrameGate> gate = gate_;
    std::shared_ptr<ShownRing> shown = shown_;
    const uint32_t holdMs = device_.testPresentedHoldMs();
    [drawable addPresentedHandler:^(id<MTLDrawable> d) {
        // Only what the system did with the picture: shown (and when) or not. The permit is the completed handler's.
        const double at = d.presentedTime;
        auto settle = ^{
            if (at > 0.0)
            {
                gate->unshownRun.store(0, std::memory_order_relaxed);
                shown->tell(picture, int64_t(at * 1e9) + steadyMinusUptimeNs());
            }
            else
            {
                gate->unshownRun.fetch_add(1, std::memory_order_relaxed);
                shown->tell(picture, -1);
            }
        };
        if (holdMs == 0)
            settle();
        else
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(holdMs) * int64_t(NSEC_PER_MSEC)), dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), settle);
    }];
    if (permit)
        device_.presentDrawable(drawable, target, minimumDuration, ^{ gate->give(); });
    else
        device_.presentDrawable(drawable, target, minimumDuration);
    return hidden ? PresentStatus::Occluded : PresentStatus::Shown;
}

void MetalSwapchain::resize(uint32_t w, uint32_t h)
{
    if (w == 0 || h == 0)
        refuse("Swapchain::resize: the size is 0");
    device_.wait(device_.mark());
    for (const std::shared_ptr<TextureImpl> &b : slots_)
        if (b.use_count() != 1)
            refuse("Swapchain::resize: a back buffer is still held or retired elsewhere (the buffers are the swap chain's own)");
    if (holdsPermit_) {
        holdsPermit_ = false; // the frame that was waited for is dropped
        gate_->give();
    }
    @autoreleasepool {
        slots_.clear();
        drawable_ = nil;
        width_ = w;
        height_ = h;
        layer_.drawableSize = CGSizeMake(w, h);
        makeSlots();
    }
}

DisplayTiming MetalSwapchain::displayTiming()
{
    @autoreleasepool {
        NSScreen *screen = [NSThread isMainThread] ? DisplayClock::screenOf(layer_) : nil;
        if (clock_ && screen != nil && DisplayClock::idOf(screen) != clock_->displayId())
            clock_.reset(); // the window moved to another screen: its refresh grid is that screen's
        if (!clock_) {
            clock_ = std::make_unique<DisplayClock>(screen != nil ? screen : DisplayClock::screenOf(layer_));
            clock_->wait(250);
        }
    }
    return clock_->timing();
}

} // namespace

std::unique_ptr<Swapchain> createSwapchain(Device &device, const SwapchainDesc &d)
{
    return std::make_unique<MetalSwapchain>(static_cast<DeviceImpl &>(device), d);
}

} // namespace kamata::rhi::metal
