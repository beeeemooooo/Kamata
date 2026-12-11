#pragma once
// The own pacer's decisions (docs/behaviour/render-present.md 2): for each picture, whether the simulation steps a tick before it and how far between the
// last two ticks it shows (`alpha`), from the display time the picture is predicted to appear at. Pure and integer: the same display times give the same
// timings, bit for bit, on every compiler (V7), and no time is accumulated in a float. The loop that samples the times (a presenter) and the clock it reads
// are elsewhere; deterministic mode feeds this the times of a counter clock.
#include <cstdint>

#include "core/clock.h"
#include "core/outcome.h"

namespace kamata::render {

constexpr core::Nanoseconds kNanosecondsPerSecond = 1'000'000'000;
constexpr std::int64_t kTicksPerSecond = 60;

// What the presenter knows of the display.
struct DisplayDescription {
  core::Nanoseconds refreshPeriod = 0;   // of a fixed display (59.94 Hz is 16,683,333)
  bool variableRefresh = false;          // a panel that waits for the picture (VRR)
  core::Nanoseconds fastestPeriod = 0;   // VRR: the panel's shortest period (its highest rate)
};

enum class PacingKind : std::uint8_t {
  Fixed,        // a whole number of pictures to a tick: the tick before every `framesPerTick`th picture, drawn at alpha j / framesPerTick (60, 120, 180, 240 Hz, and VRR)
  Accumulated,  // any other rate (90, 144, 165 Hz): 0 or 1 tick a picture by an accumulator, alpha from the display time
  // Pictures on no grid (`uncappedPacing`): each is timed by the clock at the moment it starts (the presenter's `now`, no sleep), so a picture comes as soon as the machine can draw it, and is
  // interpolated to its own time. Accumulated's arithmetic, except that no picture is counted as dropped and the game time a picture counts is at most one tick's: a picture slower than 60 a second
  // slows the game (never two ticks in a picture) and a long stall loses the rest of its time. `framePeriod` is then only the tick's (the presenter needs a period).
  Uncapped,
};

// The most ticks one picture steps when it owes some (`Pacing::catchUp`): a stall of more pictures than this loses the rest of its game time, as the original's did, and the simulation never
// runs away after a long stall.
constexpr std::uint32_t kMaxTicksPerPicture = 4;

struct Pacing {
  PacingKind kind = PacingKind::Fixed;
  std::uint32_t framesPerTick = 1;       // Fixed only
  core::Nanoseconds framePeriod = 0;     // the time between two pictures: the display's, or for VRR the multiple of 60 chosen
  // Fixed or Accumulated (the rule is `host::catchesUp`): the pictures the display could not show (`FrameTiming::dropped`) still owe their ticks, at most `kMaxTicksPerPicture` for the picture that is shown, so that the simulation keeps
  // 60 ticks to the real second on a display that cannot show 60 (owner, 2026-11-25: "always 60"). Off (the default everywhere else): a dropped picture loses its game time, the original's way
  // of a hitch. The host sets it only for the pacing it falls back to when the display cannot show 60 (`host::fallbackPacing`) and for the own clock at 60 a second. Accumulated pacing on the own clock
  // (`host::choosePacingFor`, owner 2026-11-29) uses it too: a picture counts the time it took, at most `kMaxTicksPerPicture` ticks' worth, and steps the ticks that holds.
  bool catchUp = false;
  // Uncapped only (0: none, as `--rate uncapped`): the cap that keeps a variable-refresh panel's pictures under the top of its range (`--vrr`, owner 2026-12-01). `minPicturePeriod` is the average time between
  // two pictures' starts: the presenter sleeps to a grid of the clock with that spacing (a sleep that overshoots does not add up; a late picture starts at once and no burst follows). `tightestPicturePeriod`
  // (0: none) is the floor under any one gap: no start comes sooner than that after the last (the panel's own period, so the overshoot of one sleep cannot make a pair of pictures faster than the panel can
  // show). Not the picture period of any grid (`framePeriod` stays the tick's).
  core::Nanoseconds minPicturePeriod = 0, tightestPicturePeriod = 0;
};

// Fixed pacing at `picturesPerTick` pictures to a tick (at least 1), the picture period exact to the nanosecond: 60, 120, 180 and 240 Hz for 1 to 4. The deterministic
// mode's and the tests' way to a Pacing; a display's comes from `choosePacing`. (A hand-built Pacing is not refused: a Fixed one with no pictures to a tick counts as 1
// and one with no period never drops a picture.)
Pacing fixedPacing(std::uint32_t picturesPerTick);

// The pacing of pictures drawn as fast as the machine goes (`PacingKind::Uncapped`), the tick still 60 a second; with a `minPicturePeriod` (the average) and a `tightestPicturePeriod` (the floor under any
// one gap) the pictures are capped (`--vrr`).
Pacing uncappedPacing(core::Nanoseconds minPicturePeriod = 0, core::Nanoseconds tightestPicturePeriod = 0);

// The mode for a display (PLAN 6.3). A fixed display whose rate is within half a percent of a multiple of 60 is Fixed at that multiple (59.94 Hz is 60 and runs the
// simulation 0.1 % slow, 60.2 Hz runs it 0.3 % fast: this is a speed change, not only a presentation choice); any other rate above 60 Hz is Accumulated. A variable
// display runs Fixed at the largest multiple of 60 it reaches to the same half percent, so at the top of its range (a 144 Hz panel runs 120, a 240 Hz panel 240); ours,
// since PLAN 6.3's "below the panel's top" can only be met by the pictures' own timer. Fails for a display that cannot be paced (no period, longer than a second, or
// a rate below 60 Hz: the simulation would run slow).
core::Outcome<Pacing> choosePacing(const DisplayDescription& display);

// What the pacer carries from one picture to the next (state in the replay's sense: the timing of a picture depends on it and on the display time only).
struct PacerState {
  bool started = false;
  std::uint64_t frame = 0;                    // pictures decided so far
  std::uint32_t phase = 0;                    // Fixed: the picture's place in its tick, 0 to framesPerTick - 1
  core::Nanoseconds lastDisplay = 0;          // the display time of the last
  std::int64_t carried = 0;                   // Accumulated: the time since the last tick, in 1/60 ns (one tick is kNanosecondsPerSecond of them)
};

// What the pacer's host learned about the compositor while timing the pictures, told once with the picture it first applies to (the loop logs it and marks the frame log's row).
enum class PacingEventKind : std::uint8_t {
  None,
  RefreshRejected,   // the compositor's period was not the display's: the presenter switched to its refresh fallback
  MultipleBelieved,  // the pictures are shown every whole number of reported periods for a long time: believed (a GPU-bound run, or a compositor that reports a multiple)
  SteppedDown,       // the pictures kept missing flips: the presenter went to the next even rate below (`RateStepper`); `reported` and `measured` are the picture period before and after
  SteppedUp,         // the GPU has room again: the presenter went back to the next even rate above; `reported` and `measured` are the picture period before and after
  ProbedUp,          // the probe policy (the Mac's, `RatePolicy`): the presenter went up to try the next even rate above; kept if a judged window holds it, else a SteppedDown follows; periods as SteppedUp
};
struct PacingEvent {
  PacingEventKind kind = PacingEventKind::None;
  core::Nanoseconds reported = 0;     // the compositor's period
  core::Nanoseconds measured = 0;     // the period the pictures were really shown at
  core::Nanoseconds fallbackPeriod = 0;   // RefreshRejected: the picture period the presenter fell back to
  bool tookExpectedRate = false;         // RefreshRejected: that period is the host's expected rate (`RefreshFallback::ifMeasured`), not the generic fallback's
};

struct FrameTiming {
  std::uint32_t ticks = 0;            // the ticks the simulation steps before this picture: 0 or 1, and more only with `Pacing::catchUp` (never more than `kMaxTicksPerPicture`)
  PacingEvent event;                  // a presenter's notice about the compositor, with the picture it applies to; none from the pacer itself
  float alpha = 1.0f;                 // 0 to 1: where between the last two ticks' states the picture is (1: the newest)
  std::uint32_t dropped = 0;          // pictures the display time says were skipped since the last (a late flip): they are not drawn; no tick is lost for them unless `Pacing::catchUp` owes them
  core::Nanoseconds display = 0;      // the time the picture is predicted to appear
  std::uint64_t frame = 0;            // the picture's number
  core::Nanoseconds picturePeriod = 0;   // the pacing's picture period in force for this picture (`Pacing::framePeriod`: the rate ladder's level on a stepped run; the frame log's `picture_period_ns`)
};

struct PacerStep {
  FrameTiming timing;
  PacerState next;
};

// The state for a new pacing (the display or its mode changed): the picture count goes on, and the next picture starts a tick (Fixed phase 0, an empty accumulator,
// no last display time to measure a drop against). The caller calls it whenever it changes `Pacing`; the first picture after it ticks and, in Fixed mode, shows
// alpha 0 (the same as the first picture of a run: before the first tick there is no older state, the loop shows the first state).
PacerState rebasePacer(const PacerState& state);

// The same for a display change (`SwapchainPresenter::rearm`): a pacing that is the same number of pictures to a tick, `from` and `to` both Fixed, keeps its place in the tick (the phase), so the
// tick the change falls in is not cut short (the pictures the pacer owes a tick are all drawn: a run of 120 ticks at 4 pictures draws 480, whatever display events it saw). Any other change of
// pacing starts a tick (`rebasePacer`): the places of the old pattern mean nothing in the new one.
PacerState rebasePacer(const PacerState& state, const Pacing& from, const Pacing& to);

// The next picture, predicted to appear at `predictedDisplay`. A display time that jumps by more than a period and a half since the last picture means flips were
// missed: the pictures are counted as dropped, the tick sequence goes on unbroken (a stall of n pictures loses n pictures of game time, as the original does,
// and the simulation never catches up with a burst).
PacerStep advancePacer(const Pacing& pacing, const PacerState& state, core::Nanoseconds predictedDisplay);

}  // namespace kamata::render
