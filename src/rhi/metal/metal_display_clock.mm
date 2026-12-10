// rhi/metal/metal_display_clock.mm -- see metal_display_clock.h. A CADisplayLink of the screen (macOS 14: NSScreen's displayLinkWithTarget:selector:) on a thread with a run loop; each callback stores the next
// refresh's time and the period. Its times are CACurrentMediaTime's, moved onto the steady clock at each timing() call.
#include "rhi/metal/metal_display_clock.h"

#import <QuartzCore/CADisplayLink.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <mutex>

// The display link's target: stores each callback's times in the shared cell.
@interface KamataDisplayTick : NSObject
- (instancetype)initWithCell:(std::shared_ptr<kamata::rhi::metal::LinkCell>)cell;
- (void)tick:(CADisplayLink *)link;
@end

@implementation KamataDisplayTick {
    std::shared_ptr<kamata::rhi::metal::LinkCell> cell_;
}
- (instancetype)initWithCell:(std::shared_ptr<kamata::rhi::metal::LinkCell>)cell
{
    if ((self = [super init]))
        cell_ = std::move(cell);
    return self;
}
- (void)tick:(CADisplayLink *)link
{
    const double period = link.targetTimestamp - link.timestamp;
    if (period <= 0.0)
        return;
    cell_->periodNs.store(int64_t(period * 1e9), std::memory_order_relaxed);
    cell_->refreshNs.store(int64_t(link.targetTimestamp * 1e9), std::memory_order_release);
}
@end

namespace kamata::rhi::metal {

int64_t uptimeNs() { return int64_t(clock_gettime_nsec_np(CLOCK_UPTIME_RAW)); }
int64_t steadyNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }   // the host's clock, whichever the library makes it

uint32_t DisplayClock::idOf(NSScreen *screen)
{
    return screen == nil ? 0u : uint32_t([screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue]);
}

NSScreen *DisplayClock::screenOf(CALayer *layer)
{
    id delegate = layer.delegate;
    if ([delegate isKindOfClass:[NSView class]]) // SDL's view is its layer's delegate
        if (NSScreen *s = static_cast<NSView *>(delegate).window.screen)
            return s;
    return NSScreen.mainScreen;
}

DisplayClock::DisplayClock(NSScreen *screen) : cell_(std::make_shared<LinkCell>()), displayId_(idOf(screen))
{
    std::mutex m;
    std::condition_variable up;
    bool started = false;
    thread_ = std::thread([&, screen] {
        @autoreleasepool {
            KamataDisplayTick *target = [[KamataDisplayTick alloc] initWithCell:cell_];
            CADisplayLink *link = [screen displayLinkWithTarget:target selector:@selector(tick:)];
            if (link != nil)
            {
                const float top = screen.maximumFramesPerSecond > 0 ? float(screen.maximumFramesPerSecond) : 60.0f; // the panel's top rate (120 on ProMotion, 60 on a fixed display): what the pacer treats the period as
                link.preferredFrameRateRange = CAFrameRateRangeMake(std::min(30.0f, top), top, top);
                [link addToRunLoop:[NSRunLoop currentRunLoop] forMode:NSRunLoopCommonModes];
            }
            {
                std::lock_guard<std::mutex> l(m);
                loop_ = CFRunLoopGetCurrent();
                CFRetain(loop_);
                started = true;
                up.notify_one(); // under the lock: the constructor may return, and destroy `up`, the moment it is released
            }
            // Slices of 100 ms, so that a stop asked for at any time ends the loop at the next slice at the latest (no lost CFRunLoopStop). A run loop with no source returns at once: then it sleeps.
            while (!stop_.load(std::memory_order_acquire))
                if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false) == kCFRunLoopRunFinished)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
            [link invalidate];
        }
    });
    std::unique_lock<std::mutex> l(m);
    up.wait(l, [&] { return started; });
}

DisplayClock::~DisplayClock()
{
    stop_.store(true, std::memory_order_release);
    CFRunLoopStop(loop_); // ends the slice at once; if the loop was not running yet the flag does it
    thread_.join();
    CFRelease(loop_);
}

bool DisplayClock::wait(uint32_t timeoutMs) const
{
    for (uint32_t i = 0; i <= timeoutMs && cell_->refreshNs.load(std::memory_order_acquire) == 0; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return cell_->refreshNs.load(std::memory_order_acquire) != 0;
}

DisplayTiming DisplayClock::timing() const
{
    DisplayTiming t;
    const int64_t refresh = cell_->refreshNs.load(std::memory_order_acquire);
    const int64_t period = cell_->periodNs.load(std::memory_order_relaxed);
    if (refresh == 0 || period <= 0)
        return t;
    t.valid = true;
    t.refreshNs = refresh + steadyMinusUptimeNs();
    t.refreshPeriodNs = period;
    return t;
}

} // namespace kamata::rhi::metal
