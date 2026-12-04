#pragma once
// The even rate a display-timed run steps down to when its pictures keep missing flips, and back up when the GPU has room (docs/behaviour/render-present.md 5g; owner, 2026-12-01, "Do the combined
// fix"). A fixed display whose rate is a multiple of 60 shows `top` pictures to a tick (240 Hz: 4). When the machine cannot draw that many (RT at 4K: about 5.7 ms a picture against 4.17), the
// pictures that miss flips come at uneven times and the game feels worse than at the next rate that divides the display's evenly: 120, then 60. The levels are the divisors of `top` (4: 4, 2, 1;
// 6: 6, 3, 2, 1), each a multiple of 60 Hz, so the simulation is still 60 ticks a second at every one of them; only the pictures to a tick change.
//
// Pure and integer: the presenter hands it the start of each picture and the cost of each picture the GPU has finished, and applies the moves it answers with.
//  - Down: `kDownWindows` windows (seconds) in a row in which the pictures drawn are `kMissPercent` or more short of the flips the window held at the level's period (a hitch is not that, and a window that
//    holds under a quarter of its pictures is a stall's) and the median cost of a picture is at least `kBusyPercent` of the level's period (cheap pictures that come short are a load's hitch: with no costs
//    told the stepper never steps down). The pictures are counted, not the flips the pacer calls dropped: on a display that flips when a late picture is done the pacer's drops are rare while
//    the game's ticks, which follow the pictures, run at 70 % (measured 2026-12-01: 165 pictures a second of a 240 Hz pacing, 41 ticks a second, 4 % of the pictures dropped).
//  - Up: the level above has room for `hold` windows in a row: the window is not missing and the 95th percentile of the pictures' cost in it is at most `kRoomPercent` of the higher level's picture
//    period. A step down soon after a step up (`kFlapSeconds`) doubles the hold (to `kMostHold`), so a run on the edge of the two rates does not flap; one that stays up resets it.
// It decides only; it never touches the pacing itself.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/clock.h"

namespace kamata::render {

enum class RateMove : std::uint8_t { None, Down, Up };

class RateStepper {
 public:
  static constexpr core::Nanoseconds kWindow = 1'000'000'000;   // a window is a second of the run's clock
  static constexpr unsigned kMissPercent = 8;                    // the flips of a window (its time over the level's period) that had no picture, for the window to count as missing: just over the refresh monitor's 5 %, so a run it no longer rejects does not stay short (cheap pictures, a hitch, are told apart by `kBusyPercent`)
  static constexpr unsigned kLeastShare = 4;                     // a window must hold at least 1/4 of the game's 60 pictures a second, or it is a stall's and counts for nothing
  static constexpr unsigned kDownWindows = 2;                    // windows in a row that miss, to step down
  static constexpr unsigned kBusyPercent = 50;                   // a short window is the machine's when the median cost of a picture is this much of the level's period (a hitch's pictures are cheap)
  static constexpr unsigned kRoomPercent = 75;                  // the p95 cost of a picture over the higher level's picture period, for a window to have room
  static constexpr unsigned kBaseHold = 5;                       // windows with room, to step up
  static constexpr unsigned kMostHold = 80;
  static constexpr unsigned kFlapSeconds = 30;                   // a step down within this of a step up doubles the hold
  static constexpr unsigned kForgetSeconds = 120;                // a step down this long after the last step up forgets the doubling
  static constexpr std::size_t kMostCosts = 512;                 // cost samples kept for a window (up to 512 pictures a second)
  static constexpr std::size_t kLeastCosts = 30;                 // fewer than this in a window say nothing of the room

  RateStepper() = default;   // off: no level, never moves
  // `top` pictures to a tick at the display's own rate (at least 2 to have a level below), `displayPeriod` the display's picture period at it.
  RateStepper(std::uint32_t top, core::Nanoseconds displayPeriod);

  bool enabled() const { return top_ >= 2; }
  std::uint32_t picturesPerTick() const { return level_; }   // the current level (the top's, until a step down)
  std::uint32_t top() const { return top_; }
  // The picture period at `pictures` pictures to a tick.
  core::Nanoseconds periodAt(std::uint32_t pictures) const { return pictures == 0 ? 0 : displayPeriod_ * top_ / pictures; }

  // One picture, started at `now` (the presenter's clock). Answers the move the window that it closes decides on (the level is then already the new one).
  RateMove observe(core::Nanoseconds now);
  // The cost of a picture (start to the GPU's end of it) the GPU has finished.
  void noteCost(core::Nanoseconds cost);
  // The run was idle or its timeline restarted: the window in progress is not a window.
  void restartWindow();

 private:
  std::uint32_t lower() const;    // the next level below the current one (0: none)
  std::uint32_t higher() const;   // the next level above (0: none)
  bool hasRoom() const;           // the closed window's costs against the higher level's period
  bool isBusy() const;            // the window's median cost against this level's period
  core::Nanoseconds costPercentile(unsigned percent) const;   // of the window's costs; 0 when too few
  RateMove close(core::Nanoseconds now);

  std::uint32_t top_ = 0, level_ = 0;
  core::Nanoseconds displayPeriod_ = 0;
  core::Nanoseconds windowStart_ = 0;
  bool windowOpen_ = false;
  std::uint64_t pictures_ = 0;   // the window's pictures
  std::array<core::Nanoseconds, kMostCosts> costs_{};
  std::size_t costCount_ = 0;
  unsigned missing_ = 0, roomy_ = 0, hold_ = kBaseHold;
  core::Nanoseconds lastUp_ = 0;
  bool everUp_ = false;
};

}  // namespace kamata::render
