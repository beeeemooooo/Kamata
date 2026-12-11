#pragma once
// The pacing of a windowed run (docs/behaviour/host-race.md 4): the rate asked for (`--rate`: the program's own clock), else the compositor's refresh, else, when the compositor
// gives none, 60 a second on the program's own clock. With `--vrr` the clock is always the program's own: the pictures come as fast as the machine draws them, capped at `kVrrCapPercent` of the compositor's top rate (an explicit `--rate N` is the top of the range, as before).
// A pure function of its values, so it is tested with no window. It also says how the pictures are presented, so the one description is the whole of the pacing.
#include <cstdint>
#include <string>
#include <vector>

#include "core/clock.h"
#include "core/outcome.h"
#include "host/rate_choice.h"
#include "render/present/plan/pacer.h"

namespace kamata::host {

// How a picture is handed over: the display's own flips pace it (a present that waits for the vertical blank), or the program's clock paces it and the present does not wait,
// with or without the tearing flag a variable-refresh panel needs.
enum class Presentation : std::uint8_t { DisplaySync, OwnClock, OwnClockTearing };

struct PacingChoice {
  render::Pacing pacing;
  Presentation presentation = Presentation::DisplaySync;
  std::string description;   // one phrase for the run's report
  bool unpaced = false;      // fast-forward: the presenter's timeline is a count of periods that is never waited for (`SwapchainPresenterConfig::unpaced`)

  // The display times are the program's own (a rate asked for, no timing from the compositor, or a variable-refresh panel): the presenter paces on its clock.
  bool ownClock() const { return presentation != Presentation::DisplaySync; }
};

// What the command line asks of the pacing: `--rate` (the display's, a fixed rate, or uncapped: as fast as the machine draws) and `--vrr`. The simulation is 60 ticks a second in every choice: a display rate that is not
// a multiple of 60 (90, 144, 165) is Accumulated (0 or 1 tick a picture, the picture interpolated to its own time), a multiple is Fixed (a tick before every n-th picture), uncapped is Accumulated on the clock.
struct PacingRequest {
  RateChoice rate;
  bool variableRefresh = false;
  bool fastForward = false;   // `--fast-forward`: a developer's run that steps a tick a picture as fast as the machine goes (not paced by any clock or display)
  // Whether the system allows tearing presents (`rhi::Swapchain::tearingAvailable`), false until the swap chain says so. An uncapped rate needs it: without it the pacing is the display's, with a note
  // in the description.
  bool tearingAvailable = false;
  // The program runs under Wine or Proton (`host::live::runningUnderWine`). Its compositor timing is then a synthetic grid with no relation to the real flips, and (measured at a frame latency of 1; the Wine default is now 2, host/frame_latency_choice.h, with the same pacing)
  // the display-timed path misses flips once the CPU and the GPU time of a picture sum to nearly a period (docs/status/k10/deck-pacing.md 3): a display whose rate is not a multiple of 60 is paced on the program's own clock.
  bool underWine = false;
  // The rate ladder's way up is a probe (`render::RatePolicy::probing`): the Mac (Metal), whose GPU clock governor lowers the clock at the lower level so the costs measured there never predict the level
  // above (render-present.md 5g, "the Mac's policy"). False: Windows' rule, unchanged. Set from the backend that was built (`live::ladderProbesFor`).
  bool probeLadder = false;
};

// The tearing rule, in one place: whether the swap chain must be made with the tearing flag for this request (a variable-refresh panel, fast-forward, uncapped), and what is refused when the system
// then has none (`--vrr` and `--fast-forward` cannot run without it; uncapped falls back to the display's pacing in `choosePacingFor`). Empty: nothing is refused.
bool wantsTearing(const PacingRequest& request);
std::string tearingRefusal(const PacingRequest& request);

// `--vrr`: the pictures are capped at this percentage of the panel's top rate (owner, 2026-12-01: capped a little under it so that the panel never leaves its variable-refresh range). A sleep-timed cap overshoots by
// a fraction of a millisecond now and then; at 240 Hz one period is 4.17 ms, so 3 % (0.13 ms) leaves more than the sleep's error, where "3 fps less" (1.25 %) would not. 97 % is 232 a second at 240 Hz, 139 at 144 (the description says them rounded down).
constexpr std::int64_t kVrrCapPercent = 97;

// What the compositor says of the display (`rhi::DisplayTiming`): whether it said anything, and the refresh period.
struct CompositorTiming {
  bool valid = false;
  core::Nanoseconds period = 0;
  // The refresh of the window's display mode as the system lists it (SDL's current mode, exact), 0 when unknown. The compositor's period can drift from it (DWM's in full screen, an independent flip); on Windows proper
  // the mode is then what the pictures show (`choosePacingFor`, render-present.md 5b).
  core::Nanoseconds modePeriod = 0;
};

// (How far the compositor's period may be from the mode's before the mode wins, and how far a rejected window's measure may be from it for the presenter to take the mode's pacing, is one tolerance:
// `render::RefreshFallback::kExpectedRatePercent`. The owner's case, 2026-12-09, was 0.03 % between the mode and the pictures, and 19 % between the mode and a drifted DWM report.)

// The pacing for a display mode's own refresh: the program's own clock at exactly `modePeriod` (`render::choosePacing` on it, as `--rate N` makes it; Fixed pictures to a tick for a multiple of 60, Accumulated
// otherwise), presented as `Presentation::OwnClock`, always with catch-up: this path has no refresh check and no rate ladder, so a GPU that cannot hold the mode must not slow the game, and the ticks of the pictures
// it misses are still stepped (60 a second, as the ladder's lower levels and the 60 fallback do). Fails for a period the pacer cannot pace (below 60 Hz, or 0).
core::Outcome<PacingChoice> pacingForMode(core::Nanoseconds modePeriod);

// How a pacing's pictures meet the 60 ticks a second, for the run's report: "N pictures to a tick" (Fixed), or "0 or 1 tick a picture, each picture interpolated" (Accumulated; uncapped says so). The line
// that read "1 pictures to a tick" for a 90 Hz display was `framesPerTick`'s default, which Accumulated pacing does not use.
std::string describePictures(const render::Pacing& pacing);

// Fails for a rate or period `choosePacing` cannot pace, except a display the compositor says refreshes below 60 Hz (not with `--vrr`): that gets `fallbackPacing`, since the simulation
// must keep 60 ticks to the second on a display that cannot show 60 (owner, 2026-11-25).
core::Outcome<PacingChoice> choosePacingFor(const PacingRequest& request, const CompositorTiming& compositor);

// Catch-up (`Pacing::catchUp`) is set for an own-clock pacing at 60 a second (`--rate 60`, with or without `--vrr`), for `fallbackPacing`, and (owner, 2026-11-29) for the own clock on Accumulated pacing (`--rate 90`; the
// display's own 90 Hz under Wine or Proton), nowhere else.
// What a windowed run falls back to when the display cannot be paced as it reports: 60 pictures a second on the program's own clock, presented without waiting for the vertical blank
// (`Presentation::OwnClock`), and with `Pacing::catchUp`, so that the ticks of the pictures the display could not show are still stepped (render-present.md 5b). Catch-up is decided by one rule, `catchesUp` in pacing_choice.cpp, applied to every pacing made there. Used for
// a display below 60 Hz and for a compositor whose reported period the pictures do not bear out (`render::RefreshFallback`).
PacingChoice fallbackPacing();

// The even rates below a Fixed display pacing of two or more pictures to a tick (render-present.md 5g): for each divisor of its pictures to a tick below it, largest first, a Fixed pacing whose period is that many of
// the display's periods (240 Hz: 120 and 60; 180: 60; 360: 180, 120 and 60), with catch-up. Empty for any other pacing (one picture to a tick, Accumulated, Uncapped).
std::vector<render::Pacing> lowerRates(const render::Pacing& top);

}  // namespace kamata::host
