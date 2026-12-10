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
#include "render/present/plan/rate_stepper.h"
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
    // A GPU-bound run is not a lying compositor (owner's bug, 2026-12-01: RT at 4K on a 240 Hz panel, 5.1 to 6.7 ms intervals against a reported 4.17, the GPU's end of a picture a median of 5.6 ms after its
    // start). The intervals are continuous (the display flips when the late picture is done), no whole multiple, and the machine's own time for a picture explains them: Bound, never Reject. Without the
    // costs (a device that cannot time, a deterministic clock) the same intervals are rejected as before, which pins that the cost is what decides.
    {
      constexpr Nanoseconds reported = 4'166'600;
      const auto bound = [&](bool withCost) {
        Feed feed;
        std::array<RefreshVerdictKind, 3> kinds{};
        for (std::size_t w = 0; w < kinds.size(); ++w) {
          RefreshVerdict last;
          for (std::size_t k = 0; k < RefreshMonitor::kWindow + (w == 0 ? 1 : 0); ++k) {
            if (withCost) feed.monitor.noteCost(5'600'000 + static_cast<Nanoseconds>(k % 7) * 20'000);
            last = feed.picture(5'000'000 + static_cast<Nanoseconds>(k % 17) * 100'000, reported);   // 5.0 to 6.6 ms
          }
          kinds[w] = last.kind;
        }
        return kinds;
      };
      for (const RefreshVerdictKind kind : bound(true)) CHECK(kind == RefreshVerdictKind::Bound);
      const auto without = bound(false);
      CHECK(without[0] == RefreshVerdictKind::Pending && without[1] == RefreshVerdictKind::Reject);
      Feed feed;
      for (std::size_t k = 0; k < 60; ++k) feed.monitor.noteCost(5'600'000);
      const RefreshVerdict v = feed.window(5'700'000, reported);
      CHECK(v.kind == RefreshVerdictKind::Bound && v.measured == 5'700'000 && v.cost == 5'600'000);
    }
    // The cost explains an interval only when it is most of it: the Deck's lying compositor (90 Hz reported over 60 shown, cheap pictures of 3 ms every 16.7 ms) is still rejected, a picture that is more than
    // 80 % of the interval is not told from a GPU-bound one (reported 90 over a 60 Hz panel with pictures that take 14 ms: nothing to tell it by, and a game that cannot make 90 anyway), and an interval
    // SHORTER than reported is never explained by cost (a display faster than it says).
    {
      Feed cheap;
      for (std::size_t k = 0; k < 60; ++k) cheap.monitor.noteCost(3'000'000);
      CHECK(cheap.window(k60, k90).kind == RefreshVerdictKind::Pending && cheap.window(k60, k90, false).kind == RefreshVerdictKind::Reject);
      Feed heavy;
      for (std::size_t k = 0; k < 60; ++k) heavy.monitor.noteCost(14'000'000);
      CHECK(heavy.window(k60, k90).kind == RefreshVerdictKind::Bound);
      Feed edge;   // 80 % exactly explains, a little less does not
      for (std::size_t k = 0; k < 60; ++k) edge.monitor.noteCost(8'000'000);
      CHECK(edge.window(10'000'000, 7'000'000).kind == RefreshVerdictKind::Bound);
      Feed under;
      for (std::size_t k = 0; k < 60; ++k) under.monitor.noteCost(7'999'999);
      CHECK(under.window(10'000'000, 7'000'000).kind == RefreshVerdictKind::Pending);
      Feed faster;
      for (std::size_t k = 0; k < 60; ++k) faster.monitor.noteCost(3'000'000);
      CHECK(faster.window(3'000'000, 4'166'600).kind == RefreshVerdictKind::Pending);   // 0.72 periods: the display is not the 240 Hz it reports, whatever the pictures cost
      Feed few;   // fewer than half a window of costs say nothing
      for (std::size_t k = 0; k < 29; ++k) few.monitor.noteCost(14'000'000);
      CHECK(few.window(k60, k90).kind == RefreshVerdictKind::Pending);
    }
    // Pictures that miss flips on a fixed display are shown a whole number of periods apart, a mix of ones, twos and threes: such a window never rejects the period (the owner's item: "intervals near a whole
    // number of the reported period must not reject"), whichever whole number the median falls on and with a few percent of jitter, and with no cost told. Each interval to its nearest whole number is the same
    // test as the median's here: a window with nine tenths of its intervals on the grid has its median on it. 1.5 periods (the game-mode case) is near no whole number and still rejects.
    {
      constexpr Nanoseconds p = 4'166'600;
      const auto mix = [&](std::size_t ones, std::size_t twos, Nanoseconds jitter) {   // 60 intervals: `ones` of one period, `twos` of two, the rest of three
        Feed feed;
        std::array<RefreshVerdictKind, 3> kinds{};
        for (std::size_t w = 0; w < kinds.size(); ++w) {
          RefreshVerdict last;
          for (std::size_t k = 0; k < RefreshMonitor::kWindow + (w == 0 ? 1 : 0); ++k) {
            const std::size_t slot = (k * 7) % RefreshMonitor::kWindow;   // the three are interleaved, not in runs
            const Nanoseconds whole = (slot < ones ? 1 : slot < ones + twos ? 2 : 3) * p;
            last = feed.picture(whole + (k % 2 ? jitter : -jitter), p);
          }
          kinds[w] = last.kind;
        }
        return kinds;
      };
      for (const auto& [ones, twos] : {std::pair<std::size_t, std::size_t>{20, 20}, {35, 15}, {10, 40}, {5, 5}}) {   // the median on one period, on two, on three
        for (const RefreshVerdictKind kind : mix(ones, twos, 150'000)) CHECK(kind == RefreshVerdictKind::Agrees || kind == RefreshVerdictKind::Inconclusive || kind == RefreshVerdictKind::InconclusiveLong);
      }
      Feed half;   // the game-mode case: every interval 1.5 periods
      CHECK(half.window(p * 3 / 2, p).kind == RefreshVerdictKind::Pending && half.window(p * 3 / 2, p, false).kind == RefreshVerdictKind::Reject);
    }
    // A cheap run on a panel that is a quarter of what it reports (reported 240, shown at 60: every interval four periods) is a whole multiple, as before: inconclusive, never a rejection; the fifth is told once.
    // The rate ladder is what turns it into the right rate: its pictures are four periods apart, so it steps down to 60.
    {
      Feed feed;
      for (int w = 0; w < 4; ++w) CHECK(feed.window(16'666'667, 4'166'667, w == 0).kind == RefreshVerdictKind::Inconclusive);
      CHECK(feed.window(16'666'667, 4'166'667, false).kind == RefreshVerdictKind::InconclusiveLong);
    }
  }

  // The rate ladder's stepper (rate_stepper.h): pictures drawn a second against the flips of a window, the stall rule, the room for the way back, the hold that doubles when the two rates flap.
  {
    constexpr Nanoseconds p240 = 4'166'667;
    // Pictures every `interval` ns from `*clock` for `seconds` of the clock, each followed by `cost` told; the last move that was not None.
    const auto run = [](RateStepper& stepper, Nanoseconds& clock, Nanoseconds interval, double seconds, Nanoseconds cost) {
      RateMove last = RateMove::None;
      const Nanoseconds end = clock + static_cast<Nanoseconds>(seconds * 1e9);
      std::size_t downs = 0, ups = 0;
      while (clock < end) {
        clock += interval;
        stepper.noteCost(cost);
        const RateMove move = stepper.observe(clock);
        if (move != RateMove::None) last = move;
        downs += move == RateMove::Down;
        ups += move == RateMove::Up;
      }
      return std::array<std::size_t, 3>{downs, ups, static_cast<std::size_t>(last)};
    };
    // The owner's night course: 5.8 ms pictures against a 240 Hz pacing (172 a second, 28 % short): the second window in a row steps down to 120, then to 60 when 120 is too many too (9 ms pictures).
    {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      CHECK(stepper.enabled() && stepper.picturesPerTick() == 4 && stepper.periodAt(2) == 2 * p240 && stepper.periodAt(1) == 4 * p240);
      auto r = run(stepper, clock, 5'800'000, 1.9, 5'700'000);
      CHECK(r[0] == 0 && stepper.picturesPerTick() == 4);   // one window is not sustained
      r = run(stepper, clock, 5'800'000, 0.5, 5'700'000);
      CHECK(r[0] == 1 && stepper.picturesPerTick() == 2);
      r = run(stepper, clock, 9'000'000, 5.0, 8'900'000);   // at 120 (an 8.33 ms period) the pictures are 111 a second: 7 % short, inside the tolerance
      CHECK(r[0] == 0 && stepper.picturesPerTick() == 2);
      r = run(stepper, clock, 12'000'000, 5.0, 11'900'000);   // 83 a second against 120: 31 % short
      CHECK(r[0] == 1 && stepper.picturesPerTick() == 1);
      r = run(stepper, clock, 30'000'000, 10.0, 29'000'000);   // nothing below one picture to a tick
      CHECK(r[0] == 0 && stepper.picturesPerTick() == 1);
    }
    // A hitch is not sustained misses: every second holds one 100 ms stall (10 % of 240 Hz's flips) and the rest at full rate, for a minute; and a window that holds under a quarter of its pictures is a
    // stall's (the start-up: ten pictures over two seconds, then full rate) and counts for nothing either way.
    {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      std::size_t downs = 0;
      for (int second = 0; second < 60; ++second) {
        for (int k = 0; k < 216; ++k) {
          clock += p240;
          downs += stepper.observe(clock) == RateMove::Down;
        }
        clock += 100'000'000;
        downs += stepper.observe(clock) == RateMove::Down;
      }
      CHECK(downs == 0);
      RateStepper start(4, p240);
      Nanoseconds t = 0;
      for (int k = 0; k < 10; ++k) {
        t += 200'000'000;
        CHECK(start.observe(t) == RateMove::None);
      }
      CHECK(run(start, t, p240, 5.0, 2'000'000)[0] == 0 && start.picturesPerTick() == 4);
    }
    // The way back: at 120 the next level up is clear after five windows with the 95th percentile of the cost at most 75 % of 4.17 ms (3.125 ms); a cost a little above it never goes up, the percentile
    // (not the mean or the maximum) decides, and a window that misses flips breaks the run of windows.
    {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      run(stepper, clock, 5'800'000, 2.5, 5'700'000);
      CHECK(stepper.picturesPerTick() == 2);
      auto r = run(stepper, clock, 2 * p240, 12.0, 3'200'000);
      CHECK(r[1] == 0 && stepper.picturesPerTick() == 2);   // 3.2 ms is over the limit
      r = run(stepper, clock, 2 * p240, 3.0, 3'100'000);
      CHECK(r[1] == 0);   // clear, but not for five windows yet
      r = run(stepper, clock, 2 * p240, 3.0, 3'100'000);
      CHECK(r[1] == 1 && stepper.picturesPerTick() == 4);
      // The percentile: 6 % of the costs over the limit, the median far under: not clear (the 95th is over); 2 % over: clear.
      RateStepper pct(4, p240);
      Nanoseconds c = 0;
      run(pct, c, 5'800'000, 2.5, 5'700'000);
      std::size_t ups = 0;
      for (int k = 0; k < 120 * 12; ++k) {
        c += 2 * p240;
        pct.noteCost(k % 50 < 3 ? 6'000'000 : 1'000'000);   // 6 % high
        ups += pct.observe(c) == RateMove::Up;
      }
      CHECK(ups == 0);
      for (int k = 0; k < 120 * 12; ++k) {
        c += 2 * p240;
        pct.noteCost(k % 50 < 1 ? 6'000'000 : 1'000'000);   // 2 % high
        ups += pct.observe(c) == RateMove::Up;
      }
      CHECK(ups == 1);
    }
    // No flapping: a step down within 30 s of a step up doubles the wait for the next one (5, 10, 20 windows); a step up that holds for two minutes starts the wait afresh. And too few costs say nothing.
    {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      // Pictures until the stepper makes `want` (the slow pictures of the night course for a step down, the level's own rate and a light cost for a step up): the seconds that took, or -1 after `most`.
      const auto until = [&](RateMove want, double most) {
        const Nanoseconds begin = clock;
        while (clock - begin < static_cast<Nanoseconds>(most * 1e9)) {
          clock += want == RateMove::Down ? 5'800'000 : stepper.periodAt(stepper.picturesPerTick());
          stepper.noteCost(want == RateMove::Down ? 5'700'000 : 1'000'000);
          if (stepper.observe(clock) == want) return static_cast<double>(clock - begin) / 1e9;
        }
        return -1.0;
      };
      const auto between = [](double seconds, double low, double high) { return seconds >= low && seconds <= high; };
      CHECK(between(until(RateMove::Down, 10), 1.9, 2.1) && stepper.picturesPerTick() == 2);
      CHECK(between(until(RateMove::Up, 30), 5.0, 6.1) && stepper.picturesPerTick() == 4);     // the first wait is 5 windows
      CHECK(between(until(RateMove::Down, 10), 1.9, 2.1) && stepper.picturesPerTick() == 2);   // back down at once: the wait doubles
      CHECK(between(until(RateMove::Up, 30), 10.0, 11.1) && stepper.picturesPerTick() == 4);   // 10 windows
      run(stepper, clock, p240, 130.0, 1'000'000);                                              // holds at 240 for over two minutes
      CHECK(between(until(RateMove::Down, 10), 1.9, 3.1) && stepper.picturesPerTick() == 2);   // (the window under way held pictures at the old rate)
      CHECK(between(until(RateMove::Up, 30), 5.0, 6.1) && stepper.picturesPerTick() == 4);     // the wait is 5 windows again
      RateStepper blind(4, p240);   // never told a cost: it cannot tell the machine from a hitch, so it never steps down (nor up)
      Nanoseconds b = 0;
      for (int k = 0; k < 1200; ++k) { b += 5'800'000; blind.observe(b); }
      CHECK(blind.picturesPerTick() == 4);
    }
    // Pictures 10 % short at the top with busy costs step down (a run the refresh monitor no longer rejects must not stay short), and 55 a second, under the game's 60 and over a quarter of it, does too.
    for (const Nanoseconds interval : {static_cast<Nanoseconds>(p240 * 10 / 9), Nanoseconds{18'200'000}}) {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      CHECK(run(stepper, clock, interval, 2.5, interval - 300'000)[0] == 1 && stepper.picturesPerTick() == 2);   // (a longer run would go on down: 55 a second is short of 120 too)
    }
    // A load's hitch is not the machine (the owner's attract loop, 2026-12-01: two seconds of 87 to 178 pictures of 240 with a GPU median of 0.3 ms and a p95 of 9 to 11 ms, 34 changes in 50 minutes, some down
    // for it): the same short windows with cheap pictures (cost 0.3 ms, a few of 10 ms) never step down; with pictures that cost most of the period they do; and the cost under a hitch breaks a count of
    // missing windows (one hitch second, one busy second, one hitch second is not "sustained").
    {
      const auto shortRun = [&](Nanoseconds cheap, double seconds) {
        RateStepper stepper(4, p240);
        Nanoseconds clock = 0;
        std::size_t downs = 0;
        for (int k = 0; k < static_cast<int>(seconds * 150); ++k) {   // 150 pictures a second against 240: 37 % short
          clock += 6'666'667;
          stepper.noteCost(k % 20 == 0 ? 10'000'000 : cheap);
          downs += stepper.observe(clock) == RateMove::Down;
        }
        return downs;
      };
      CHECK(shortRun(300'000, 20.0) == 0);
      CHECK(shortRun(3'500'000, 5.0) == 1);
      RateStepper mixed(4, p240);
      Nanoseconds c = 0;
      const std::array<Nanoseconds, 3> costs{300'000, 4'000'000, 300'000};
      std::size_t downs = 0;
      for (int k = 0; k < 150 * 30; ++k) {
        c += 6'666'667;
        mixed.noteCost(costs[(k / 150) % 3]);   // a second of each, round and round
        downs += mixed.observe(c) == RateMove::Down;
      }
      CHECK(downs == 0);
    }
    // Which displays have levels: 120 Hz (2: 120, 60), 180 (3: 180, 60), 360 (6: 360, 180, 120, 60) go down by divisors; one picture to a tick, or a period of nothing, is off and never moves.
    {
      Nanoseconds clock = 0;
      const auto levels = [&](std::uint32_t top, Nanoseconds period) {
        RateStepper stepper(top, period);
        std::vector<std::uint32_t> seen{stepper.picturesPerTick()};
        for (int step = 0; step < 8; ++step) {
          const Nanoseconds end = clock + 3'000'000'000;
          while (clock < end && stepper.picturesPerTick() == seen.back()) {   // 60 % of the level's pictures, two seconds of them
            clock += stepper.periodAt(stepper.picturesPerTick()) * 5 / 3;
            stepper.noteCost(stepper.periodAt(stepper.picturesPerTick()));   // busy: a picture costs the level's period
            stepper.observe(clock);
          }
          if (stepper.picturesPerTick() != seen.back()) seen.push_back(stepper.picturesPerTick());
        }
        return seen;
      };
      CHECK((levels(2, 8'333'333) == std::vector<std::uint32_t>{2, 1}) && (levels(3, 5'555'556) == std::vector<std::uint32_t>{3, 1}));
      CHECK((levels(6, 2'777'778) == std::vector<std::uint32_t>{6, 3, 2, 1}) && (levels(4, p240) == std::vector<std::uint32_t>{4, 2, 1}));
      CHECK(!RateStepper(1, 16'666'667).enabled() && !RateStepper(4, 0).enabled() && !RateStepper().enabled());
      RateStepper off;
      CHECK(off.observe(5) == RateMove::None && off.observe(5'000'000'000) == RateMove::None);
    }
    // A restart (a pause, a rebased timeline) drops the window in progress: a minute-long pause does not close a window of one picture as a stall that counts.
    {
      RateStepper stepper(4, p240);
      Nanoseconds clock = 0;
      run(stepper, clock, 5'800'000, 1.5, 5'700'000);   // one missing window and the half of another
      stepper.restartWindow();
      clock += 60'000'000'000;
      CHECK(run(stepper, clock, 5'800'000, 1.5, 5'700'000)[0] == 0 && stepper.picturesPerTick() == 4);   // the count of missing windows started again
    }

  // The Mac's policy (`RatePolicy::mac`, render-present.md 5g "the Mac's policy"; owner, 2026-12-08), on a 120 Hz display (two pictures to a tick). The machine is K13 round 9's measurements: at 120 every
  // picture is made (cost median 6.6 ms, p95 7.5: never room by the cost rule's 6.25 ms); at 60 the GPU's clock is lower (9.1 ms, p95 11.9; under the heavy load 12 ms, still one picture a flip); a heavy
  // shot at 120 misses one flip in four (96 pictures a second, 20 % short) with 8.5 ms pictures. Each move restarts the window, as the presenter does.
  {
    constexpr Nanoseconds p120 = 8'333'333;
    struct Move {
      Nanoseconds at;
      RateMove move;
      bool probe;
    };
    struct Sim {
      RateStepper stepper;
      Nanoseconds clock = 0, at120 = 0, total = 0, rampUntil = 0, ramp = 0;   // `ramp`: after a probe's step up, this long of the heavy load (the GPU clock coming back up)
      std::uint64_t k = 0;
      std::vector<Move> moves;
      void go(double seconds, bool heavy) {
        const Nanoseconds end = clock + static_cast<Nanoseconds>(seconds * 1e9);
        while (clock < end) {
          ++k;
          const bool top = stepper.picturesPerTick() == 2;
          const bool load = heavy || clock < rampUntil;
          Nanoseconds interval = 2 * p120, cost = load ? 12'000'000 : (k % 20 == 0 ? 11'900'000 : 9'100'000);
          if (top) {
            interval = load && k % 4 == 0 ? 2 * p120 : p120;
            cost = load ? 8'500'000 : (k % 20 == 0 ? 7'500'000 : 6'600'000);
            at120 += interval;
          }
          clock += interval;
          total += interval;
          stepper.noteCost(cost);
          const RateMove move = stepper.observe(clock);
          if (move == RateMove::None) continue;
          moves.push_back({clock, move, stepper.probing()});
          if (move == RateMove::Up && stepper.probing()) rampUntil = clock + ramp;
          stepper.restartWindow();
        }
      }
      std::size_t count(RateMove move, Nanoseconds from = 0) const {
        std::size_t n = 0;
        for (const Move& m : moves) n += m.move == move && m.at >= from;
        return n;
      }
    };
    const auto seconds = [](Nanoseconds ns) { return static_cast<double>(ns) / 1e9; };
    // The default policy is the rule as it was (the PC's): the constants, no probe.
    CHECK((RatePolicy{} == RatePolicy{RateStepper::kDownWindows, false, 0, RateStepper::kFlapSeconds, RateStepper::kForgetSeconds}) && !(RatePolicy{} == RatePolicy::mac()));
    CHECK(RatePolicy::mac().probe && RatePolicy::mac().downWindows == 3 && RatePolicy::mac().probeWarmWindows == 1 && RatePolicy::mac().flapSeconds == 60 && RatePolicy::mac().forgetSeconds == 120);
    // One heavy shot of 4 s in a light run: the Mac steps down after three short windows and is back at 120 within 8 s of the shot's end, by a probe that is kept (no step down follows for a minute); the
    // old rule (the default policy) steps down after two and never comes back (the costs at 60 have no room: the owner's attract run).
    {
      Sim mac{RateStepper(2, p120, RatePolicy::mac())};
      mac.go(30.0, false);
      CHECK(mac.moves.empty());
      mac.go(4.0, true);
      const Nanoseconds shotEnd = mac.clock;
      CHECK(mac.moves.size() == 1 && mac.moves[0].move == RateMove::Down && seconds(mac.moves[0].at) > 32.4 && seconds(mac.moves[0].at) < 34.1);   // three windows into the shot (the first may be the one it starts in)
      mac.go(60.0, false);
      CHECK(mac.moves.size() == 2 && mac.moves[1].move == RateMove::Up && mac.moves[1].probe && seconds(mac.moves[1].at - shotEnd) < 8.0);
      CHECK(!mac.stepper.probing() && mac.stepper.picturesPerTick() == 2 && mac.count(RateMove::Down, shotEnd) == 0);
      Sim pc{RateStepper(2, p120)};
      pc.go(30.0, false);
      pc.go(4.0, true);
      CHECK(pc.moves.size() == 1 && pc.moves[0].move == RateMove::Down && seconds(pc.moves[0].at) < 32.1);   // two windows into the shot
      pc.go(60.0, false);
      CHECK(pc.moves.size() == 1 && pc.stepper.picturesPerTick() == 1);   // stays at 60: the old bug, kept on the PC
    }
    // The way down needs three missing windows on the Mac, two on the PC (pictures every 11 ms against 8.33: 24 % short, busy).
    {
      for (const bool probing : {false, true}) {
        RateStepper stepper(2, p120, probing ? RatePolicy::mac() : RatePolicy{});
        Nanoseconds clock = 0;
        const auto r = run(stepper, clock, 11'000'000, 2.9, 10'900'000);   // two windows closed
        CHECK(r[0] == (probing ? 0u : 1u));
        if (probing) CHECK(run(stepper, clock, 11'000'000, 0.6, 10'900'000)[0] == 1 && stepper.picturesPerTick() == 1);   // the third
      }
    }
    // Sustained overload (ten minutes of the heavy load): the Mac stays at 60, probing with a doubling wait (5, 10, 20, 40, 80, 80 ... windows), each probe undone within its two windows (the warm one and
    // the judged one); the run spends under 5 % of its time at 120 and makes few moves.
    {
      Sim mac{RateStepper(2, p120, RatePolicy::mac())};
      mac.go(600.0, true);
      const std::size_t probes = mac.count(RateMove::Up), downs = mac.count(RateMove::Down);
      CHECK(probes >= 8 && probes <= 12 && downs == probes + 1 && mac.stepper.picturesPerTick() == 1);
      CHECK(static_cast<double>(mac.at120) / static_cast<double>(mac.total) < 0.05 && mac.stepper.hold() == RateStepper::kMostHold);
      bool fast = true, allProbes = true;
      for (std::size_t m = 1; m < mac.moves.size(); ++m) {
        if (mac.moves[m].move != RateMove::Down || mac.moves[m - 1].move != RateMove::Up) continue;
        fast = fast && seconds(mac.moves[m].at - mac.moves[m - 1].at) < 2.1;   // a failed probe costs two windows, not the three of a sustained step down
      }
      for (const Move& m : mac.moves) allProbes = allProbes && (m.move != RateMove::Up || m.probe);
      CHECK(fast && allProbes);
    }
    // Two unrelated shots, the second over two minutes after the first's recovery (`forgetSeconds`, 120): it does not inherit a doubled wait, so it is back within 8 s as well. (Before the round-10 review
    // the shots were 20 s apart; with `flapSeconds` 60 a second shot that soon is the marginal load below and waits twice as long, by design.)
    {
      Sim mac{RateStepper(2, p120, RatePolicy::mac())};
      mac.go(30.0, false);
      mac.go(4.0, true);
      mac.go(130.0, false);
      CHECK(mac.stepper.picturesPerTick() == 2 && mac.count(RateMove::Up) == 1);
      mac.go(4.0, true);
      const Nanoseconds secondEnd = mac.clock;
      CHECK(mac.stepper.picturesPerTick() == 1 && mac.stepper.hold() == RateStepper::kBaseHold);
      mac.go(30.0, false);
      CHECK(mac.count(RateMove::Up, secondEnd) == 1 && mac.stepper.picturesPerTick() == 2);
      CHECK(seconds(mac.moves.back().at - secondEnd) < 8.0);
    }
    // A marginal load (K13 round 10 review): 120 holds for `held` seconds after each kept probe, then the heavy load misses until the step down; 60 is always light. With the round-10 values (flap 10 s,
    // forget 10 s) every step down came 13 s or more after the up, so the hold went back to 5 and the run cycled every 20 s for ever; raising only the forget (10, 60) keeps the hold at 5 and cycles
    // as well. The Mac's policy doubles the hold (a step down within a minute of the up) to its most, so the cycles thin out to one every 90 s or more.
    {
      const auto marginal = [](const RatePolicy& policy, double held) {
        Sim mac{RateStepper(2, p120, policy)};
        mac.go(10.0, false);
        while (mac.clock < 610'000'000'000) {
          const bool at120 = mac.stepper.picturesPerTick() == 2;
          const bool heavy = mac.moves.empty() || (at120 && mac.clock - mac.moves.back().at > static_cast<Nanoseconds>(held * 1e9));
          mac.go(0.1, heavy);
        }
        return std::pair{mac.count(RateMove::Down), mac.stepper.hold()};
      };
      for (const double held : {10.0, 15.0, 19.0}) {
        const auto old = marginal(RatePolicy{3, true, 1, 10, 10}, held), forgetOnly = marginal(RatePolicy{3, true, 1, 10, 60}, held), now = marginal(RatePolicy::mac(), held);
        CHECK(old.first >= 20 && old.second == RateStepper::kBaseHold);
        CHECK(forgetOnly.first >= 20 && forgetOnly.second == RateStepper::kBaseHold);
        CHECK(now.first <= 10 && now.second == RateStepper::kMostHold);
      }
    }
    // The probe's first window is the GPU clock's ramp (here 0.9 s of the heavy load after the step up) and is not judged: the probe is kept on the judged window that holds 120.
    {
      Sim mac{RateStepper(2, p120, RatePolicy::mac())};
      mac.ramp = 900'000'000;
      mac.go(10.0, false);
      mac.go(4.0, true);
      mac.go(30.0, false);
      CHECK(mac.count(RateMove::Up) == 1 && mac.count(RateMove::Down) == 1 && mac.stepper.picturesPerTick() == 2);
    }
    // A pause in a probe (restartWindow) ramps afresh: after the warm window, a pause, then 0.9 s of the ramp again: that window is the warm one again, not the judged one.
    {
      Sim mac{RateStepper(2, p120, RatePolicy::mac())};
      mac.go(10.0, false);
      mac.go(4.0, true);
      for (int step = 0; step < 300 && mac.count(RateMove::Up) == 0; ++step) mac.go(0.1, false);   // (bounded: a stepper that never probes fails, it does not hang)
      CHECK(mac.count(RateMove::Up) == 1);
      mac.go(1.05, false);   // the warm window has closed; the judged one has just begun
      mac.stepper.restartWindow();
      mac.clock += 30'000'000'000;
      mac.ramp = 0;
      mac.rampUntil = mac.clock + 900'000'000;   // the clock ramps again after the pause
      mac.go(30.0, false);
      CHECK(mac.count(RateMove::Down) == 1 && mac.stepper.picturesPerTick() == 2);
    }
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
