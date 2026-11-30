#pragma once
// Whether the refresh period a compositor reports is the one the pictures are really shown at (docs/behaviour/render-present.md 5b). Some compositors state a period that is not the
// display's (a game-mode session that reports its fastest mode while the panel runs at 60 Hz) and give no presentation feedback to contradict it; a pacer that believed it would run the
// simulation at the wrong speed. The monitor needs nothing but the presenter's own clock: a picture that waits on the swap chain's frame-latency object with a cheap frame starts when the
// display is ready for it, so the time between two such starts is the display's period. Pure and integer: the presenter hands it one observation per picture and applies the verdicts.
//
// The monitor owns the rule of which intervals count (a clean one), the window, the re-arm when the compositor's period changes, and the hysteresis (two disagreeing windows in a row).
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
  Inconclusive,       // a full window whose median is a whole number (two or more) of reported periods: pictures that miss flips, which proves nothing against the period
  InconclusiveLong,   // the fifth Inconclusive window in a row, told once (a GPU-bound run on a right display, or a compositor that reports a multiple of the real rate)
  Reject,             // two full windows in a row disagree: `measured` is the median of the second
};

struct RefreshVerdict {
  RefreshVerdictKind kind = RefreshVerdictKind::Pending;
  core::Nanoseconds measured = 0;    // the median of the window (every kind but Pending)
  std::int64_t multiple = 0;         // Inconclusive kinds: the whole number of reported periods the median is
};

class RefreshMonitor {
 public:
  static constexpr std::size_t kWindow = 60;               // clean intervals a verdict is made of (a second at 60 pictures)
  static constexpr std::int64_t kTolerancePercent = 5;      // how far the median may be from the reported period
  static constexpr unsigned kRejectWindows = 2;             // disagreeing windows in a row that reject the period
  static constexpr unsigned kLongInconclusive = 5;          // inconclusive windows in a row that are told once

  // One picture, in order. A display-timed picture needs a positive reported period (a precondition: the caller has a valid compositor timing for it). A change of the reported period starts the
  // monitor afresh (the display changed).
  RefreshVerdict observe(const RefreshObservation& picture);

 private:
  RefreshVerdict window();

  core::Nanoseconds reported_ = 0;
  core::Nanoseconds lastStart_ = 0;
  bool lastClean_ = false;           // the last picture can anchor an interval: waited, shown, display-timed and cheap (body under half a period)
  std::array<core::Nanoseconds, kWindow> window_{};
  std::size_t count_ = 0;
  unsigned disagreeing_ = 0, inconclusive_ = 0;
};

}  // namespace kamata::render
