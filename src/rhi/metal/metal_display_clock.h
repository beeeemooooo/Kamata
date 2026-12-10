// rhi/metal/metal_display_clock.h -- the refresh grid of one screen, from a CADisplayLink on a thread of its own (K13 phase 3, slice 12; the review of PR #626, N3 and S3). Objective-C++ only: the swap chain
// (metal_swapchain.mm) owns one and moves it to another screen when the window does.
#pragma once

#import <AppKit/AppKit.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include "rhi/present/swapchain.h"

namespace kamata::rhi::metal {

// CACurrentMediaTime's clock (mach_absolute_time; CLOCK_UPTIME_RAW) and libc++'s std::chrono::steady_clock here (CLOCK_MONOTONIC_RAW, mach_continuous_time, which also counts the machine's sleep) differ by the
// time the machine slept (11 days on the machine of slice 12): a time of one is moved to the other with the difference of the two read together.
int64_t uptimeNs();
int64_t steadyNs();
inline int64_t steadyMinusUptimeNs() { return steadyNs() - uptimeNs(); }

// The newest refresh the display link told, in CACurrentMediaTime's nanoseconds. Shared with the link's target, which may outlive the clock by a callback.
struct LinkCell
{
    std::atomic<int64_t> refreshNs{0};
    std::atomic<int64_t> periodNs{0};
};

// The display link of `screen` and the thread that runs it. The destructor stops the thread (a flag the run loop's 100 ms slices look at, and a wake-up), invalidates the link and joins: it cannot hang if it runs
// before the loop has started (review S3: a CFRunLoopStop that came first was lost).
class DisplayClock
{
public:
    explicit DisplayClock(NSScreen *screen);
    ~DisplayClock();
    DisplayClock(const DisplayClock &) = delete;
    DisplayClock &operator=(const DisplayClock &) = delete;

    // The first callback may be a few milliseconds away: waits for it up to `timeoutMs`; false when none came.
    bool wait(uint32_t timeoutMs) const;
    // The grid on the steady clock; not valid before the first callback. Reads two atomics and two clocks.
    DisplayTiming timing() const;
    // The screen's number (CGDirectDisplayID), 0 when it has none.
    uint32_t displayId() const { return displayId_; }
    // The screen of a window's view (the layer's delegate is SDL's view), else the main screen; nil when there is none at all.
    static NSScreen *screenOf(CALayer *layer);
    static uint32_t idOf(NSScreen *screen);

private:
    std::shared_ptr<LinkCell> cell_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    CFRunLoopRef loop_ = nullptr;
    uint32_t displayId_ = 0;
};

} // namespace kamata::rhi::metal
