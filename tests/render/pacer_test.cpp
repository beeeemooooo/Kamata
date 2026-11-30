// The own pacer (src/render/present/plan/pacer.h): pure decisions from display times. What each check protects is stated at it.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

#include "check.h"
#include "core/clock.h"
#include "render/present/plan/pacer.h"
#include "render/present/plan/refresh_monitor.h"

using namespace kamata::render;
using kamata::core::Nanoseconds;
using core_ns = kamata::core::Nanoseconds;

namespace {

// The period of a display of `hertz` (a whole number) as the exact rational rounded the way a display query would: the time of picture k is floor(k * 1e9 / hertz).
Nanoseconds displayTime(std::int64_t hertz, std::int64_t picture, Nanoseconds origin = 1'000'000) { return origin + picture * kNanosecondsPerSecond / hertz; }

Pacing pacingOf(std::int64_t hertz) {
  DisplayDescription display;
  display.refreshPeriod = kNanosecondsPerSecond / hertz;
  const auto pacing = choosePacing(display);
  CHECK(pacing.ok());
  return pacing.ok() ? pacing.value : Pacing{};
}

struct Run {
  std::vector<FrameTiming> timings;
  std::uint64_t ticks = 0;
  std::uint64_t dropped = 0;
};

// `pictures` pictures of a display of `hertz`, the display time of each given by `time(k)`.
template <class Time>
Run run(const Pacing& pacing, std::int64_t pictures, Time time) {
  Run result;
  PacerState state;
  for (std::int64_t k = 0; k < pictures; ++k) {
    const PacerStep step = advancePacer(pacing, state, time(k));
    result.timings.push_back(step.timing);
    result.ticks += step.timing.ticks ? 1 : 0;
    result.dropped += step.timing.dropped;
    state = step.next;
  }
  return result;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPacerUnit() {
  // The mode by the display (PLAN 6.3): 60, 120, 180 and 240 Hz are Fixed at 1, 2, 3 and 4 pictures to a tick; 59.94 Hz is 60; 144 and 165 Hz are Accumulated.
  for (const std::int64_t hertz : {60, 120, 180, 240}) {
    const Pacing pacing = pacingOf(hertz);
    CHECK(pacing.kind == PacingKind::Fixed && pacing.framesPerTick == hertz / 60);
  }
  DisplayDescription ntsc;
  ntsc.refreshPeriod = 16'683'333;
  CHECK(choosePacing(ntsc).ok() && choosePacing(ntsc).value.kind == PacingKind::Fixed && choosePacing(ntsc).value.framesPerTick == 1);
  for (const std::int64_t hertz : {90, 144, 165}) CHECK(pacingOf(hertz).kind == PacingKind::Accumulated);
  // The uncapped pacing (K10 F1): a picture counts at most one tick's time, so a slow picture ticks once and a 5 s stall is no drop and no second tick.
  {
    const Pacing u = uncappedPacing();
    CHECK(u.kind == PacingKind::Uncapped && u.framePeriod == 16'666'667);
    PacerState state;
    state = advancePacer(u, state, 1'000'000).next;
    const PacerStep slow = advancePacer(u, state, 1'000'000 + 33'000'000);
    CHECK(slow.timing.ticks == 1 && slow.timing.dropped == 0);
    const PacerStep stall = advancePacer(u, slow.next, 1'000'000 + 33'000'000 + 5 * kNanosecondsPerSecond);
    CHECK(stall.timing.ticks == 1 && stall.timing.dropped == 0 && stall.timing.alpha < 1.0f + 1e-6f);
    const PacerStep quick = advancePacer(u, stall.next, stall.timing.display + 1'000'000);
    CHECK(quick.timing.ticks == 0 && quick.timing.alpha > 0.0f);
  }
  // A variable display runs Fixed at the largest multiple of 60 the panel reaches: 144 Hz panel -> 120, a 240 Hz panel -> 240, a 100 Hz panel -> 60.
  DisplayDescription vrr;
  vrr.variableRefresh = true;
  for (const auto& [panelHz, expected] : {std::pair<std::int64_t, std::uint32_t>{144, 2}, {240, 4}, {100, 1}}) {
    vrr.fastestPeriod = kNanosecondsPerSecond / panelHz;
    const auto pacing = choosePacing(vrr);
    CHECK(pacing.ok() && pacing.value.kind == PacingKind::Fixed && pacing.value.framesPerTick == expected);
  }
  // The period of a panel as the display reports it, rounded either way, still gives its multiple: 120 Hz as 8,333,334 ns, 240 Hz as 4,166,667 ns and as 239.96 Hz.
  for (const auto& [period, expected] : {std::pair<core_ns, std::uint32_t>{8'333'334, 2}, {4'166'667, 4}, {4'167'362, 4}, {8'333'333, 2}}) {
    vrr.fastestPeriod = period;
    const auto pacing = choosePacing(vrr);
    CHECK(pacing.ok() && pacing.value.framesPerTick == expected);
  }
  vrr.fastestPeriod = 20'833'333;  // a 48 Hz panel cannot run the simulation at speed
  CHECK(!choosePacing(vrr).ok());
  // A display that cannot be paced is refused with a reason (also a period no display has).
  DisplayDescription none;
  none.refreshPeriod = 0;
  CHECK(!choosePacing(none).ok());
  none.refreshPeriod = 3 * kNanosecondsPerSecond;
  CHECK(!choosePacing(none).ok());
  none.refreshPeriod = kNanosecondsPerSecond / 30;
  CHECK(!choosePacing(none).ok());

  // 60 Hz: a tick before every picture, drawn at the newest state.
  {
    const Run r = run(pacingOf(60), 120, [](std::int64_t k) { return displayTime(60, k); });
    CHECK(r.ticks == 120 && r.dropped == 0);
    for (const FrameTiming& t : r.timings) CHECK(t.ticks && t.alpha == 1.0f);
  }
  // 240 Hz: the tick before every fourth picture, alpha 0, 1/4, 2/4, 3/4 in turn, exactly (the table of the deterministic mode too).
  {
    const Run r = run(pacingOf(240), 240, [](std::int64_t k) { return displayTime(240, k); });
    CHECK(r.ticks == 60 && r.dropped == 0);
    const float table[4] = {0.0f, 0.25f, 0.5f, 0.75f};
    bool exact = true;
    for (std::size_t k = 0; k < r.timings.size(); ++k) exact = exact && r.timings[k].alpha == table[k % 4] && r.timings[k].ticks == (k % 4 == 0 ? 1u : 0u);
    CHECK(exact);
  }
  // 144 and 165 Hz over a second: exactly 60 ticks, never two in a picture, alpha in [0, 1], and the timing is the same when run twice.
  for (const std::int64_t hertz : {144, 165}) {
    const Pacing pacing = pacingOf(hertz);
    const auto time = [hertz](std::int64_t k) { return displayTime(hertz, k); };
    const Run r = run(pacing, hertz, time);
    CHECK(r.ticks == 60);  // the first picture's tick is the game's first state, then 59 more over the second less one picture
    bool ok = r.dropped == 0;
    for (const FrameTiming& t : r.timings) ok = ok && t.alpha >= 0.0f && t.alpha <= 1.0f;
    CHECK(ok);
    const Run again = run(pacing, hertz, time);
    bool same = again.timings.size() == r.timings.size();
    for (std::size_t k = 0; same && k < r.timings.size(); ++k) same = again.timings[k].ticks == r.timings[k].ticks && again.timings[k].alpha == r.timings[k].alpha;
    CHECK(same);
  }
  // Ten seconds at 144 Hz: no drift (the tick count is the time, to a tick).
  {
    const Run r = run(pacingOf(144), 1440, [](std::int64_t k) { return displayTime(144, k); });
    CHECK(r.ticks >= 600 && r.ticks <= 601);
  }

  // A late flip: the display time jumps by three periods at 240 Hz (two pictures missed). They are counted as dropped, the tick pattern goes on unbroken (no
  // tick is skipped and none is doubled), so the game loses those pictures' time.
  {
    const Pacing pacing = pacingOf(240);
    const Run r = run(pacing, 12, [](std::int64_t k) { return displayTime(240, k < 5 ? k : k + 2); });
    CHECK(r.dropped == 2 && r.timings[5].dropped == 2);
    bool pattern = true;
    for (std::size_t k = 0; k < r.timings.size(); ++k) pattern = pattern && r.timings[k].ticks == (k % 4 == 0 ? 1u : 0u);
    CHECK(pattern);
    CHECK(r.ticks == 3);
  }
  // The same at 144 Hz (Accumulated): the game time of the missed pictures is lost, not caught up with: no picture has two ticks, and over the following
  // pictures the ticks come at the display's pace.
  {
    const Pacing pacing = pacingOf(144);
    const Run r = run(pacing, 288, [](std::int64_t k) { return displayTime(144, k < 100 ? k : k + 72); });  // a stall of half a second: 72 pictures, a whole number of nanoseconds, so the rounding of the display times stays the same
    CHECK(r.dropped == 72);
    const Run steady = run(pacing, 288, [](std::int64_t k) { return displayTime(144, k); });
    bool lost = r.timings.size() == steady.timings.size();  // the game time of the missed pictures is lost: every picture is the steady run's, tick and alpha
    for (std::size_t k = 0; lost && k < r.timings.size(); ++k) lost = r.timings[k].ticks == steady.timings[k].ticks && r.timings[k].alpha == steady.timings[k].alpha;
    CHECK(lost);
  }

  // Catch-up on the own clock at 90 Hz (Accumulated, owner 2026-11-29): the game time follows the clock. Every 5th picture is a miss (the flip comes a period late), and over ten seconds the ticks are those of the
  // clock, 60 a second to within one; without catch-up the same run loses the missed pictures' time (about 52 a second). No picture steps more than two ticks here, and a stall of five seconds steps the bound.
  {
    Pacing pacing = pacingOf(90);
    const auto missing = [](std::int64_t k) { return displayTime(90, k + k / 5); };   // every 5th picture is late by one period
    const std::int64_t pictures = 720;                                                 // the clock reads 863 periods: 9.6 seconds
    pacing.catchUp = true;
    const Run caught = run(pacing, pictures, missing);
    std::uint32_t most = 0;
    std::uint64_t total = 0;
    for (const FrameTiming& t : caught.timings) most = std::max(most, t.ticks), total += t.ticks;
    CHECK(caught.dropped == 143 && most == 2 && total >= 575 && total <= 577);   // 720 pictures and 143 misses are 863 periods of 90 Hz: 575.3 ticks
    pacing.catchUp = false;
    const Run lost = run(pacing, pictures, missing);
    std::uint64_t lostTicks = 0;
    for (const FrameTiming& t : lost.timings) lostTicks += t.ticks;
    CHECK(lostTicks < 560);   // the old behaviour: the missed pictures' time is lost
    pacing.catchUp = true;
    // The bound: a stall of five seconds steps the most a picture may and the rest of its time is lost; the next picture is an ordinary one.
    PacerState state;
    state = advancePacer(pacing, state, displayTime(90, 0)).next;
    const PacerStep stall = advancePacer(pacing, state, displayTime(90, 0) + 5 * kNanosecondsPerSecond);
    CHECK(stall.timing.ticks == kMaxTicksPerPicture && stall.next.carried < kNanosecondsPerSecond);
    const PacerStep after = advancePacer(pacing, stall.next, stall.timing.display + kNanosecondsPerSecond / 90);
    CHECK(after.timing.ticks <= 1 && after.timing.dropped == 0);
    // A resume (a display change, the pause's end) forgets the gap: its first picture is one tick and nothing is carried, however long the pause.
    const PacerState resumed = rebasePacer(stall.next);
    CHECK(!resumed.started && resumed.carried == 0);
    const PacerStep first = advancePacer(pacing, resumed, stall.timing.display + 60 * kNanosecondsPerSecond);
    CHECK(first.timing.ticks == 1 && first.timing.dropped == 0);
    const PacerStep second = advancePacer(pacing, first.next, first.timing.display + kNanosecondsPerSecond / 90);
    CHECK(second.timing.ticks <= 1);
  }

  // A display time that does not advance gives a picture with no time passed: no tick and no drop.
  {
    const Pacing pacing = pacingOf(144);
    PacerState state;
    state = advancePacer(pacing, state, 5'000'000).next;
    const PacerStep same = advancePacer(pacing, state, 5'000'000);
    CHECK(!same.timing.ticks && same.timing.dropped == 0);
  }

  // A Pacing built by hand with nothing in it does not divide by zero: no picture is dropped, a Fixed one with no pictures to a tick is one to a tick.
  {
    PacerState state;
    state = advancePacer(Pacing{}, state, 0).next;
    const PacerStep step = advancePacer(Pacing{}, state, 1);
    CHECK(step.timing.dropped == 0 && step.timing.ticks && step.timing.alpha == 1.0f);
    Pacing empty;
    empty.framesPerTick = 0;
    empty.framePeriod = 1000;
    CHECK(advancePacer(empty, {}, 0).timing.ticks);
  }

  // A change of mode (the display changed): the pictures go on from a tick boundary, with no early tick and no jump in alpha. At 240 Hz the sixth picture is the
  // third of its tick; after the change to 120 Hz the next picture starts a tick at alpha 0, and the pattern of 120 Hz goes on from there.
  {
    PacerState state;
    for (int k = 0; k < 6; ++k) state = advancePacer(fixedPacing(4), state, displayTime(240, k)).next;
    CHECK(state.phase == 2);
    state = rebasePacer(state);
    CHECK(state.frame == 6 && state.phase == 0 && !state.started);
    const Pacing half = fixedPacing(2);
    const PacerStep first = advancePacer(half, state, displayTime(120, 0));
    CHECK(first.timing.ticks && first.timing.alpha == 0.0f && first.timing.dropped == 0 && first.timing.frame == 6);
    const PacerStep second = advancePacer(half, first.next, displayTime(120, 1));
    CHECK(!second.timing.ticks && second.timing.alpha == 0.5f);
    // A display change onto the same pictures to a tick keeps the place in the tick; any other pattern starts a tick.
    PacerState mid;
    for (int k = 0; k < 6; ++k) mid = advancePacer(fixedPacing(4), mid, displayTime(240, k)).next;
    CHECK(rebasePacer(mid, fixedPacing(4), fixedPacing(4)).phase == 2 && !rebasePacer(mid, fixedPacing(4), fixedPacing(4)).started);
    CHECK(rebasePacer(mid, fixedPacing(4), fixedPacing(2)).phase == 0);   // another pictures-to-a-tick: the phase of 2 means nothing in it
    PacerState carrying = mid;   // an Accumulated state may hold both a leftover phase and a carried time: neither passes into the other pattern
    carrying.carried = 500'000'000;
    const PacerState toFixed = rebasePacer(carrying, pacingOf(144), fixedPacing(4)), toAccumulated = rebasePacer(carrying, fixedPacing(4), pacingOf(144));
    CHECK(toFixed.phase == 0 && toFixed.carried == 0 && toAccumulated.phase == 0 && toAccumulated.carried == 0);
    CHECK(rebasePacer(carrying, fixedPacing(4), fixedPacing(4)).carried == 0 && rebasePacer(carrying, fixedPacing(4), fixedPacing(4)).frame == 6);
    // From Fixed to Accumulated the old accumulator is gone and the first picture ticks.
    PacerState owed;
    owed.carried = 900'000'000;
    const Pacing accumulated = pacingOf(144);
    CHECK(advancePacer(accumulated, rebasePacer(owed), displayTime(144, 0)).timing.ticks);
    CHECK(advancePacer(accumulated, rebasePacer(owed), displayTime(144, 0)).next.carried == 0);
  }

  // The refresh monitor (refresh_monitor.h), fed one observation a picture. Each check stands for a rule and fails without it; the rules are in the header.
  {
    struct Feed {
      RefreshMonitor monitor;
      Nanoseconds clock = 0;
      // One picture that started `interval` after the last, cheap, shown, display-timed and waited, unless a flag says otherwise.
      RefreshVerdict picture(Nanoseconds interval, Nanoseconds reported, bool waited = true, bool shown = true, bool timed = true, Nanoseconds body = 2'000'000) {
        clock += interval;
        RefreshObservation o;
        o.started = clock;
        o.body = body;
        o.reported = reported;
        o.waited = waited;
        o.shown = shown;
        o.displayTimed = timed;
        return monitor.observe(o);
      }
      // A window's worth of pictures (the first of a run has no interval before it: one more than the window); the last verdict.
      RefreshVerdict window(Nanoseconds interval, Nanoseconds reported, bool first = true) {
        RefreshVerdict last;
        for (std::size_t k = 0; k < RefreshMonitor::kWindow + (first ? 1 : 0); ++k) {
          last = picture(interval, reported);
          if (k + 1 < RefreshMonitor::kWindow + (first ? 1 : 0)) CHECK(last.kind == RefreshVerdictKind::Pending);
        }
        return last;
      }
    };
    constexpr Nanoseconds k60 = 16'666'667, k90 = 11'111'100;

    // A verdict only when a window of sixty intervals is full, by the median: a quarter of the intervals stalled does not move it. A monitor that took the mean fails the second window.
    {
      Feed feed;
      const RefreshVerdict v = feed.window(16'700'000, k60);
      CHECK(v.kind == RefreshVerdictKind::Agrees && v.measured == 16'700'000);
      RefreshVerdict last;
      for (std::size_t k = 0; k < RefreshMonitor::kWindow; ++k) last = feed.picture(k % 4 == 0 ? 40'000'000 : 16'600'000, k60);
      CHECK(last.kind == RefreshVerdictKind::Agrees && last.measured == 16'600'000);
    }
    // Two windows in a row against the period reject it, and the rejection says what was measured (the Deck: 90 Hz reported over pictures at 60).
    {
      Feed feed;
      CHECK(feed.window(k60, k90).kind == RefreshVerdictKind::Pending);   // one window against the period is not a verdict
      const RefreshVerdict v = feed.window(k60, k90, false);
      CHECK(v.kind == RefreshVerdictKind::Reject && v.measured == k60);
    }
    // "In a row": a window that agrees, or one that proves nothing (a whole number of periods), between two that disagree starts the count again. A monitor that kept the count fails both.
    {
      Feed feed;
      CHECK(feed.window(k60, k90).kind == RefreshVerdictKind::Pending);
      CHECK(feed.window(k90, k90, false).kind == RefreshVerdictKind::Agrees);
      CHECK(feed.window(k60, k90, false).kind == RefreshVerdictKind::Pending);
      Feed other;
      CHECK(other.window(17'000'000, 6'944'444).kind == RefreshVerdictKind::Pending);   // 2.45 periods: against the period
      CHECK(other.window(13'888'888, 6'944'444, false).kind == RefreshVerdictKind::Inconclusive);   // exactly two periods
      CHECK(other.window(17'000'000, 6'944'444, false).kind == RefreshVerdictKind::Pending);
    }
    // A whole multiple of the reported period (two or more) proves nothing: Inconclusive, never a disagreement; the fifth in a row is told once, the sixth is plain again. 1.5 periods (90 over 60) is no
    // multiple, and the 5 % edge: exactly 5 % off agrees, a little more does not.
    {
      Feed feed;
      const Nanoseconds gpuBound = 13'900'000, reported = 6'944'444;
      CHECK(feed.window(gpuBound, reported).kind == RefreshVerdictKind::Inconclusive);
      for (int w = 1; w < 4; ++w) CHECK(feed.window(w % 2 ? 20'833'332 : gpuBound, reported, false).kind == RefreshVerdictKind::Inconclusive);
      const RefreshVerdict fifth = feed.window(gpuBound, reported, false);
      CHECK(fifth.kind == RefreshVerdictKind::InconclusiveLong && fifth.multiple == 2 && fifth.measured == gpuBound);
      CHECK(feed.window(gpuBound, reported, false).kind == RefreshVerdictKind::Inconclusive);
      Feed edge;
      CHECK(edge.window(21'000'000, 20'000'000).kind == RefreshVerdictKind::Agrees);
      CHECK(edge.window(21'000'001, 20'000'000, false).kind == RefreshVerdictKind::Pending);
    }
    // Intervals that do not count. A wait that timed out and a picture on the own clock give no interval into them nor out of them: every other picture carries the flag, so no interval is left, and a
    // monitor that counted them would give a verdict in 61 pictures, as the control does.
    {
      for (const bool timedOut : {true, false}) {
        Feed feed;
        RefreshVerdict seen;
        for (int k = 0; k < 400; ++k) {
          const RefreshVerdict v = k % 2 == 1 ? feed.picture(k60, k60, !timedOut, true, timedOut) : feed.picture(k60, k60);
          if (v.kind != RefreshVerdictKind::Pending) seen = v;
        }
        CHECK(seen.kind == RefreshVerdictKind::Pending);
      }
      Feed control;
      CHECK(control.window(k60, k60).kind == RefreshVerdictKind::Agrees);
    }
    // A picture that was occluded, or heavy (CPU over half a period), cannot anchor an interval: the interval into it counts (its wait returned when the display was ready), the one out of it does not. The
    // pattern is clean, flagged, flagged: a third of the intervals count and are right (60 Hz), the others are 1 ms of nonsense. A monitor that anchored on the flagged pictures would count the nonsense,
    // and the window would not agree with the period.
    {
      for (const bool occluded : {true, false}) {
        Feed feed;
        RefreshVerdict last;
        std::size_t agreed = 0;
        for (int k = 0; k < 900; ++k) {
          const int kind = k % 3;   // 0 clean, 1 and 2 flagged
          const Nanoseconds interval = kind == 1 ? k60 : 1'000'000;   // into the first flagged picture counts; out of a flagged one does not
          last = feed.picture(interval, k60, true, kind == 0 || !occluded, true, kind == 0 || occluded ? 2'000'000 : 9'000'000);
          CHECK(last.kind == RefreshVerdictKind::Pending || last.kind == RefreshVerdictKind::Agrees);
          if (last.kind == RefreshVerdictKind::Agrees) ++agreed;
        }
        CHECK(agreed >= 3);
      }
    }
    // A change of the reported period starts the monitor afresh: a half-full window and a disagreeing window do not carry over. After 40 intervals against one period, 60 against another are needed
    // for a verdict (a monitor that kept the 40 gives it 20 pictures early), and a window that disagreed with the first period does not count towards rejecting the second.
    {
      Feed feed;
      for (int k = 0; k < 40; ++k) CHECK(feed.picture(k60, k90).kind == RefreshVerdictKind::Pending);
      RefreshVerdict v;
      for (std::size_t k = 0; k < RefreshMonitor::kWindow + 1; ++k) {
        v = feed.picture(k60, k60);
        if (k < RefreshMonitor::kWindow) CHECK(v.kind == RefreshVerdictKind::Pending);
      }
      CHECK(v.kind == RefreshVerdictKind::Agrees);
      Feed second;
      CHECK(second.window(k60, k90).kind == RefreshVerdictKind::Pending);
      CHECK(second.window(k60, 7'000'000).kind == RefreshVerdictKind::Pending);    // the display changed: this is the first window against the new period, not the second against 90 Hz
      CHECK(second.window(k60, 7'000'000, false).kind == RefreshVerdictKind::Reject);
    }
  }

  // Catch-up (Pacing::catchUp, owner 2026-11-25 "always 60"), Fixed only. A 60 Hz pacing over a display that shows 45 pictures a second: the display time of a picture is the grid's next slot, so about
  // one in four slots has no picture. With catch-up every dropped picture's tick is stepped by the picture that is shown, and a second of pictures holds 60 ticks; without it (the default) each
  // picture steps one tick and the second holds 45. The same pictures give both, which pins the default.
  {
    const auto shownAt = [](bool catchUp, std::int64_t pictures) {
      Pacing pacing = fixedPacing(1);
      pacing.catchUp = catchUp;
      PacerState state;
      std::uint64_t ticks = 0, dropped = 0;
      std::uint32_t most = 0;
      for (std::int64_t k = 0; k < pictures; ++k) {
        // A picture every 22.2 ms, each timed at the first slot of the 60 Hz grid after its real time: slots one or two periods apart, as the presenter's timeline gives them.
        const std::int64_t slot = (k * kNanosecondsPerSecond / 45 + pacing.framePeriod - 1) / pacing.framePeriod;
        const PacerStep step = advancePacer(pacing, state, 1'000'000 + slot * pacing.framePeriod);
        state = step.next;
        ticks += step.timing.ticks;
        dropped += step.timing.dropped;
        most = std::max(most, step.timing.ticks);
      }
      return std::array<std::uint64_t, 3>{ticks, dropped, most};
    };
    const auto caught = shownAt(true, 450);   // ten seconds
    CHECK(caught[0] >= 598 && caught[0] <= 602);
    CHECK(caught[2] <= kMaxTicksPerPicture && caught[2] >= 2);
    const auto plain = shownAt(false, 450);
    CHECK(plain[0] == 450 && plain[1] == caught[1] && plain[2] == 1);
    // The limit: a stall of 37 pictures owes 4 ticks, not 38, and the pattern goes on from the next picture (the time beyond the limit is lost).
    Pacing pacing = fixedPacing(1);
    pacing.catchUp = true;
    PacerState state = advancePacer(pacing, PacerState{}, 1'000'000).next;
    const PacerStep stall = advancePacer(pacing, state, 1'000'000 + 38 * pacing.framePeriod);
    CHECK(stall.timing.dropped == 37 && stall.timing.ticks == kMaxTicksPerPicture);
    // Four pictures to a tick (240 Hz): the ticks owed are the places of the dropped pictures that were a tick's; a drop at place 3 owes nothing, a drop at place 4 (a tick's) owes its tick.
    Pacing quad = fixedPacing(4);
    quad.catchUp = true;
    PacerState q = advancePacer(quad, PacerState{}, 1'000'000).next;   // picture 0 (a tick), next place 1
    q = advancePacer(quad, q, 1'000'000 + quad.framePeriod).next;       // place 1, next 2
    q = advancePacer(quad, q, 1'000'000 + 2 * quad.framePeriod).next;   // place 2, next 3
    const PacerStep skip = advancePacer(quad, q, 1'000'000 + 5 * quad.framePeriod);   // places 3 and 4 were dropped (4 was a tick's), 5 is shown
    CHECK(skip.timing.dropped == 2 && skip.timing.ticks == 1 && skip.timing.alpha == 0.25f);
    const PacerStep plainSkip = advancePacer(fixedPacing(4), q, 1'000'000 + 5 * quad.framePeriod);
    CHECK(plainSkip.timing.ticks == 0 && plainSkip.timing.dropped == 2 && plainSkip.timing.alpha == 0.75f);   // without catch-up the pattern goes on from the next place
  }

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("pacer_unit: ok\n");
  return 0;
}
