// rhi/present/swapchain.h -- the swap chain: the images the display shows, and the display's own timing. Public RHI surface (names no API type).
//
// A Swapchain is made on a Device from a window the host made, passed as an opaque pointer (Windows: the HWND; macOS: the window's CAMetalLayer; the RHI never makes or shows a window,
// never goes full screen and turns Alt+Enter off). It is flip-model: a few back buffers rotate, one is drawn into at a time.
//
// A frame is: waitForFrame (the frame-latency wait: returns when the swap chain can take another frame, so that the CPU runs at most `maxLatency`
// frames ahead), then record into backBuffer() with `use(buffer, UseRenderTarget)` ... `use(buffer, UsePresent)` as its last use (a readback through
// render::readTexture leaves a buffer in the copy-source state, so use(UsePresent) comes after it), submit, then present(). present() fails
// (rhi::Error) if the commands recorded so far leave the buffer in any other state than the present state.
//
// Lifetime. A Swapchain is destroyed before the Device that made it (it is not an Object: gpu.h's rule for Objects does not cover it). Its back buffers are
// its own: do not keep a share of one past a resize, and do not retire one (resize refuses when a share is left, naming the cause).
// Threads: the submit thread, as Device (gpu.h).
#pragma once

#include <cstdint>
#include <memory>

#include "rhi/gpu.h"

namespace kamata::rhi {

struct SwapchainDesc
{
    void *nativeWindow = nullptr; // required: the host's window
    uint32_t width = 0, height = 0; // pixels; 0: the window's client size
    uint32_t bufferCount = 3;       // 2 to 4
    uint32_t maxLatency = 1;        // frames the CPU may be ahead of the display (1 to bufferCount)
    bool allowTearing = false;      // asks for the tearing flag where the system has it (VRR, unlocked rate): see tearingAvailable()
};

// What present() found: Shown, or Occluded (the window is minimised, hidden or covered: the system took the frame and showed nothing, and the call
// returned at once, so a pacer that only waits on presents must sleep instead of spinning).
enum class PresentStatus : uint8_t
{
    Shown,
    Occluded,
};

// What the pacer predicted for the picture it is presenting (K13 review of PR #626). `picture` is the presenter's `FrameTiming::frame`, the frame log's number; `displayNs` is the display time the picture is meant to appear at, in nanoseconds of
// std::chrono::steady_clock: a refresh of the compositor's grid (plus what the pacer adds), or a slot of the program's own timeline; 0: no plan, present as soon as the display takes the picture. A backend that can time presents
// (Metal: presentDrawable:atTime:) keeps the picture for that time, never showing it earlier and never as "immediately" (an untimed present can replace one not yet shown), and keeps the number to answer shownAt.
struct PresentPlan
{
    std::uint64_t picture = 0;
    std::int64_t displayNs = 0;
};

// The answer of Swapchain::shownAt. Unsupported: this backend cannot say when a picture was shown (a host needs no other check). Pending: not known yet (the system says it a refresh or two after the GPU has finished the picture; ask again).
// NotShown: the system did not show the picture (dropped, or the window was hidden). Shown: `ns` is when, on the steady clock.
struct PictureShown
{
    enum class State : std::uint8_t
    {
        Unsupported,
        Pending,
        NotShown,
        Shown,
    };
    State state = State::Unsupported;
    std::int64_t ns = 0; // Shown only
};

enum class PresentMode : uint8_t
{
    Sync,    // wait for the vertical blank (interval 1)
    NoSync,  // interval 0, no tearing allowed: the frame replaces the pending one
    Tearing, // interval 0 with tearing allowed (needs tearingAvailable())
};

// What the compositor says about the display's refresh, on the timeline of std::chrono::steady_clock (nanoseconds since its epoch), so that the pacer
// reads one clock. The refreshes are the grid refreshNs + k * refreshPeriodNs: refreshNs is one the compositor is working on, within a period or so of now
// (observed on both sides of now), not "the last one". Valid when DWM could say; it is the system's composition rate (a variable-refresh panel has no
// grid: the pacer treats the period as the panel's top rate), and the numbers say nothing about a window that is not shown.
struct DisplayTiming
{
    bool valid = false;
    int64_t refreshNs = 0;        // one refresh of the grid
    int64_t refreshPeriodNs = 0; // the refresh period

    // The first refresh of the grid after `nowNs` (the grid extended in both directions); `nowNs` itself for a timing that is not valid.
    int64_t nextRefreshAfter(int64_t nowNs) const
    {
        if (!valid || refreshPeriodNs <= 0)
            return nowNs;
        const int64_t d = nowNs - refreshNs;
        int64_t k = d / refreshPeriodNs; // rounded toward zero: floor it for a refresh in the future
        if (d % refreshPeriodNs < 0)
            --k;
        return refreshNs + (k + 1) * refreshPeriodNs;
    }
};

class Swapchain
{
public:
    virtual ~Swapchain() = default;
    // Throws rhi::Error (kLimitExceeded for a bad description). The device must be one made by Device::create (Direct3D 12 or Metal).
    static std::unique_ptr<Swapchain> create(Device &device, const SwapchainDesc &desc);

    virtual uint32_t width() const = 0;
    virtual uint32_t height() const = 0;
    virtual bool tearingAvailable() const = 0; // allowTearing was asked for and the system supports it
    // Waits until the swap chain takes another frame; false if `timeoutMs` passed first.
    virtual bool waitForFrame(uint32_t timeoutMs) = 0;
    // The buffer to draw this frame into: a Texture of the RHI (RGBA8Unorm, render target and copy source). The pointer names the current buffer of the
    // chain and changes at every present(); each pointer stays valid until resize() or the swap chain's destruction.
    virtual Texture *backBuffer() = 0;
    // The default is on this base declaration, which every caller holding a Swapchain& sees (the overrides repeat no default; a default is chosen by the static type). `plan`, when given, says what the pacer predicted for this picture; a backend that cannot time a present ignores it (the Direct3D 12 chain does).
    virtual PresentStatus present(PresentMode mode, const PresentPlan *plan = nullptr) = 0;
    // When the system showed picture `picture`, by its number (`PresentPlan::picture`): see PictureShown. A backend that cannot say answers Unsupported for every picture (the default, and the Direct3D 12 chain's answer).
    virtual PictureShown shownAt(std::uint64_t picture) { (void)picture; return {}; }
    // Waits for the GPU, then makes the buffers `w` x `h`. The Texture pointers of before are gone.
    virtual void resize(uint32_t w, uint32_t h) = 0;
    virtual DisplayTiming displayTiming() = 0;
};

} // namespace kamata::rhi
