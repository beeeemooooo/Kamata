#pragma once
// Whether the refresh period a compositor reports is the one the pictures are really shown at (docs/behaviour/render-present.md 5b). Some compositors state a period that is not the
// display's (a game-mode session that reports its fastest mode while the panel runs at 60 Hz) and give no presentation feedback to contradict it; a pacer that believed it would run the
// simulation at the wrong speed. The monitor needs nothing but the presenter's own clock: a picture that waits on the swap chain's frame-latency object with a cheap frame starts when the
// display is ready for it, so the time between two such starts is the display's period. Pure and integer: the presenter hands it one observation per picture and applies the verdicts.
//
// The monitor owns the rule of which intervals count (a clean one), the window, the re-arm when the compositor's period changes, and the hysteresis (two disagreeing windows in a row). A window that
// disagrees is still not a lying compositor when the pictures are late for a reason of their own: they are shown a whole number of periods apart (Inconclusive: the median is a whole multiple, which a mix of
// ones, twos and threes has), or the machine's time for a picture (`noteCost`, the GPU's end from the picture's start) explains the interval (Bound: a GPU-bound run on a display that flips when a late picture
// is done, RT at 4K on a 240 Hz panel, 2026-12-01: the intervals are continuous, no whole multiple).
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/clock.h"

namespace kamata::render {

// What the presenter saw of one picture, when it was presented.
struct RefreshObservation {
  core::Nanoseconds started = 0;     // the clock when the picture's latency wait returned (the picture's start)
  core::Nanoseconds body = 0;        // the picture's CPU time from that start up to the present call (not the present itself, nor the GPU)
  core::Nanoseconds reported = 0;    // the compositor's refresh period for it; positive when `displayTimed`
  bool waited = false;               // the latency wait did not time out
  bool shown = false;                // the present was shown (not occluded)
  bool displayTimed = false;         // timed on the compositor's grid, not on the own clock (a picture on the own clock slept, and its start says nothing of the display)
};

enum class RefreshVerdictKind : std::uint8_t {
  Pending,            // the window is not full yet
  Agrees,             // a full window: the median is within the tolerance of the reported period
  Bound,              // a full window that disagrees with the period but is explained by the machine: the cost of a picture (start to the GPU's end) is most of the interval
  Inconclusive,       // a full window whose median is a whole number (two or more) of reported periods: pictures that miss flips, which proves nothing against the period
  InconclusiveLong,   // the fifth Inconclusive window in a row, told once (a GPU-bound run on a right display, or a compositor that reports a multiple of the real rate)
  Reject,             // two full windows in a row disagree: `measured` is the median of the second
};

struct RefreshVerdict {
  RefreshVerdictKind kind = RefreshVerdictKind::Pending;
  core::Nanoseconds measured = 0;    // the median of the window (every kind but Pending)
  std::int64_t multiple = 0;         // Inconclusive kinds: the whole number of reported periods the median is
  core::Nanoseconds cost = 0;        // the median cost of a picture the monitor was told (`noteCost`); 0: too few to say
};

class RefreshMonitor {
 public:
  static constexpr std::size_t kWindow = 60;               // clean intervals a verdict is made of (a second at 60 pictures)
  static constexpr std::int64_t kTolerancePercent = 5;      // how far the median may be from the reported period
  static constexpr unsigned kRejectWindows = 2;             // disagreeing windows in a row that reject the period
  static constexpr unsigned kLongInconclusive = 5;          // inconclusive windows in a row that are told once
  static constexpr std::int64_t kBoundCostPercent = 80;     // a window's median interval is explained by the machine when the median cost of a picture is at least this much of it

  // One picture, in order. A display-timed picture needs a positive reported period (a precondition: the caller has a valid compositor timing for it). A change of the reported period starts the
  // monitor afresh (the display changed).
  RefreshVerdict observe(const RefreshObservation& picture);

  // The time one picture took on the machine, from its start to the GPU's end of it (the frame log's `gpu_end_from_start_ns`), told when the GPU has finished it: a few pictures after `observe` saw it, so it
  // is kept as a ring of the last `kWindow` and compared by medians. Not told (the device cannot time, a deterministic clock): the monitor decides on the intervals alone.
  void noteCost(core::Nanoseconds cost);

 private:
  RefreshVerdict window();
  core::Nanoseconds medianCost() const;

  core::Nanoseconds reported_ = 0;
  core::Nanoseconds lastStart_ = 0;
  bool lastClean_ = false;           // the last picture can anchor an interval: waited, shown, display-timed and cheap (body under half a period)
  std::array<core::Nanoseconds, kWindow> window_{};
  std::size_t count_ = 0;
  std::array<core::Nanoseconds, kWindow> costs_{};
  std::size_t costNext_ = 0, costCount_ = 0;
  unsigned disagreeing_ = 0, inconclusive_ = 0;
};

}  // namespace kamata::render
