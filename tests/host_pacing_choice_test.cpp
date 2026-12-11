// The frame rate choices (K10 F1, docs/status/k10/frame-rate.md): for every display rate and for uncapped, the pacing the host chooses gives exactly 60 ticks a second over a simulated minute, never two
// ticks in a picture, and pictures that are interpolated to their own time. No window, no device: the display times are made up (a grid, or irregular intervals).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "check.h"
#include "core/clock.h"
#include "host/frame_latency_choice.h"
#include "host/live/device_support.h"
#include "host/pacing_choice.h"
#include "host/rate_choice.h"
#include "render/present/plan/pacer.h"

using namespace kamata;
using core::Nanoseconds;

int g_failures = 0;

namespace {

constexpr Nanoseconds kSecond = render::kNanosecondsPerSecond;

struct Counts {
  std::uint64_t pictures = 0, ticks = 0, withoutTick = 0, mostInAPicture = 0, dropped = 0;
  Nanoseconds span = 0;     // the last display time less the first
  bool alphaInRange = true;
  bool alphaRisesBetweenTicks = true;   // a picture with no tick of its own shows a later state than the one before it
};

// `pictures` pictures, the display time of picture k given by `time(k)`.
Counts simulate(const render::Pacing& pacing, std::int64_t pictures, const std::function<Nanoseconds(std::int64_t)>& time) {
  Counts counts;
  render::PacerState state;
  float lastAlpha = 0.0f;
  for (std::int64_t k = 0; k < pictures; ++k) {
    const render::PacerStep step = render::advancePacer(pacing, state, time(k));
    const render::FrameTiming& t = step.timing;
    ++counts.pictures;
    counts.ticks += t.ticks;
    counts.withoutTick += t.ticks == 0 ? 1 : 0;
    counts.mostInAPicture = std::max<std::uint64_t>(counts.mostInAPicture, t.ticks);
    counts.dropped += t.dropped;
    counts.alphaInRange = counts.alphaInRange && t.alpha >= 0.0f && t.alpha <= 1.0f;
    if (t.ticks == 0 && k > 0) counts.alphaRisesBetweenTicks = counts.alphaRisesBetweenTicks && t.alpha > lastAlpha;
    lastAlpha = t.alpha;
    state = step.next;
  }
  counts.span = time(pictures - 1) - time(0);
  return counts;
}

Nanoseconds gridTime(std::int64_t hertz, std::int64_t picture) { return 1'000'000 + picture * kSecond / hertz; }

// The ticks the clock owes by the end of a span, the first picture's tick counted (every pacing ticks on its first picture).
std::uint64_t ticksOwed(Nanoseconds span) { return 1 + static_cast<std::uint64_t>(span * render::kTicksPerSecond / kSecond); }

// A display the compositor reports at `hertz`, believed (`rate = 0`).
host::PacingChoice displayChoice(std::int64_t hertz) {
  const auto choice = host::choosePacingFor({host::RateChoice(0), false}, {true, kSecond / hertz});
  CHECK(choice.ok());
  return choice.ok() ? choice.value : host::PacingChoice{};
}

}  // namespace

// Every display rate, a minute of its flips: 60 ticks a second to the tick, the way the pictures meet the ticks decided by the rate.
static void aDisplayAtAnyRateRunsSixtyTicksASecond() {
  struct Case {
    std::int64_t hertz;
    render::PacingKind kind;
    std::uint32_t framesPerTick;   // Fixed only
  };
  for (const Case c : {Case{60, render::PacingKind::Fixed, 1}, {90, render::PacingKind::Accumulated, 0}, {120, render::PacingKind::Fixed, 2}, {144, render::PacingKind::Accumulated, 0},
                       {165, render::PacingKind::Accumulated, 0}, {240, render::PacingKind::Fixed, 4}}) {
    const host::PacingChoice choice = displayChoice(c.hertz);
    CHECK(!choice.ownClock() && choice.presentation == host::Presentation::DisplaySync && choice.pacing.kind == c.kind);
    if (c.kind == render::PacingKind::Fixed) CHECK(choice.pacing.framesPerTick == c.framesPerTick);
    const Counts minute = simulate(choice.pacing, c.hertz * 60, [&](std::int64_t k) { return gridTime(c.hertz, k); });
    CHECK(minute.pictures == static_cast<std::uint64_t>(c.hertz * 60));
    if (c.kind == render::PacingKind::Accumulated) CHECK(minute.ticks == ticksOwed(minute.span));
    CHECK(minute.ticks == 3600);                 // pictures at the display's rate; the first picture's tick is the game's first state
    CHECK(minute.mostInAPicture == 1 && minute.dropped == 0 && minute.alphaInRange);
    if (c.hertz > 60) CHECK(minute.withoutTick == minute.pictures - 3600);   // the pictures between the ticks
    if (c.hertz == 60) CHECK(minute.withoutTick == 0);
    if (c.kind == render::PacingKind::Accumulated) CHECK(minute.alphaRisesBetweenTicks);
    CHECK(host::describePictures(choice.pacing).find(c.kind == render::PacingKind::Fixed ? "pictures to a tick" : "interpolated") != std::string::npos);
  }
}

// 90 Hz is the deck's panel: 90 pictures a second, 60 ticks (a tick before two of every three pictures), whatever the compositor's rounding of the period.
static void ninetyHertzIsNotATickAPicture() {
  for (const Nanoseconds period : {11'111'111, 11'111'100, 11'111'112, 11'110'000}) {
    const auto choice = host::choosePacingFor({host::RateChoice(0), false}, {true, period});
    CHECK(choice.ok() && choice.value.pacing.kind == render::PacingKind::Accumulated && choice.value.pacing.framePeriod == period);
    const Counts second = simulate(choice.value.pacing, 90, [&](std::int64_t k) { return 1'000'000 + k * period; });
    CHECK(second.ticks == 60 && second.withoutTick == 30 && second.mostInAPicture == 1);
  }
  // The same on the program's own clock: --rate 90, and kamata.ini's rate = 90 (the same value).
  const auto asked = host::choosePacingFor({host::RateChoice(90), false}, {false, 0});
  CHECK(asked.ok() && asked.value.ownClock() && asked.value.pacing.kind == render::PacingKind::Accumulated && asked.value.pacing.catchUp);   // (catch-up at 90, owner 2026-11-29)
  const Counts minute = simulate(asked.value.pacing, 90 * 60, [](std::int64_t k) { return gridTime(90, k); });
  CHECK(minute.ticks == 3600 && minute.mostInAPicture == 1);
}

// What the old report showed (BASELINES, K8 Deck pacing): a compositor that says 90 Hz over pictures really shown at 60 Hz. The pacing follows the display times it is given, so it runs about 40 ticks a
// second (two thirds speed). That is the failure the presenter's refresh check (`RefreshMonitor`) answers, and it is not `choosePacing` choosing one picture to a tick.
static void aCompositorThatLiesAboutNinetyHertzRunsTwoThirdsSpeedUntilTheCheckRejectsIt() {
  const auto choice = host::choosePacingFor({host::RateChoice(0), false}, {true, 11'111'100});
  CHECK(choice.ok());
  const Counts second = simulate(choice.value.pacing, 60, [](std::int64_t k) { return gridTime(60, k); });
  CHECK(second.ticks >= 38 && second.ticks <= 42);
  CHECK(second.mostInAPicture == 1);
}

// --rate N on the program's own clock: any rate from 60 to 1000, the same ticks.
static void aRateAskedForRunsSixtyTicksASecond() {
  for (const std::int64_t hertz : {60, 90, 100, 120, 144, 165, 240, 500}) {
    const auto choice = host::choosePacingFor({host::RateChoice(static_cast<std::uint32_t>(hertz)), false}, {true, 6'944'444});
    CHECK(choice.ok() && choice.value.ownClock());
    const Counts minute = simulate(choice.value.pacing, hertz * 60, [&](std::int64_t k) { return gridTime(hertz, k); });
    CHECK(minute.mostInAPicture == 1 && minute.alphaInRange);
    if (choice.value.pacing.kind == render::PacingKind::Accumulated) CHECK(minute.ticks == ticksOwed(minute.span));
    CHECK(minute.ticks >= 3599 && minute.ticks <= 3601);   // the period of the pacing is rounded to the nanosecond (500 Hz and 165 Hz are not whole)
  }
}

// --vrr (owner, 2026-12-01): the pictures come as fast as the machine draws them (the uncapped path, presented with tearing) and no faster than `kVrrCapPercent` of the panel's top rate, so the panel never leaves its
// variable-refresh range; 60 ticks a second whatever the picture rate (the game time of a picture is its own, at most a tick's). The cap is the rounded-up period of that share of the rate, in one named constant.
static void aVariableRefreshPanelRunsSixtyTicksASecondUnderACap() {
  for (const std::int64_t panelHz : {90, 120, 144, 165, 240, 360}) {
    const Nanoseconds period = kSecond / panelHz;
    const auto choice = host::choosePacingFor({host::RateChoice(0), true}, {true, period});
    CHECK(choice.ok() && choice.value.ownClock() && choice.value.presentation == host::Presentation::OwnClockTearing && choice.value.pacing.kind == render::PacingKind::Uncapped);
    const Nanoseconds cap = choice.value.pacing.minPicturePeriod;
    CHECK(cap == (period * 100 + host::kVrrCapPercent - 1) / host::kVrrCapPercent && cap > period && cap * 100 < period * 104 && !choice.value.pacing.catchUp);   // a little under the top rate: 97 %
    CHECK(choice.value.pacing.tightestPicturePeriod == period);   // and no pair of pictures closer than the panel's own period
    CHECK(choice.value.description.find("variable refresh") != std::string::npos && choice.value.description.find(std::to_string(kSecond / cap) + " a second") != std::string::npos);
    // A minute of pictures exactly at the cap (what a machine that could draw faster gives): 3,600 ticks, none more than one in a picture, none dropped.
    const std::int64_t pictures = 60 * kSecond / cap;
    const Counts minute = simulate(choice.value.pacing, pictures, [&](std::int64_t k) { return 5'000'000 + k * cap; });
    CHECK(minute.ticks >= 3599 && minute.ticks <= 3601 && minute.mostInAPicture == 1 && minute.dropped == 0);
  }
  // A panel whose capped rate would be under the game's 60 (a 60 Hz panel) keeps the Fixed pacing on the own timer at its top, as before: a cap under 60 a second would run the game slow.
  const auto sixty = host::choosePacingFor({host::RateChoice(0), true}, {true, kSecond / 60});
  CHECK(sixty.ok() && sixty.value.pacing.kind == render::PacingKind::Fixed && sixty.value.pacing.framesPerTick == 1 && sixty.value.pacing.minPicturePeriod == 0);
  // An explicit rate with --vrr is the top of the range (not capped again), and a compositor that gives no timing keeps the old 60.
  const auto asked = host::choosePacingFor({host::RateChoice(120), true}, {true, kSecond / 240});
  CHECK(asked.ok() && asked.value.pacing.kind == render::PacingKind::Fixed && asked.value.pacing.framesPerTick == 2 && asked.value.presentation == host::Presentation::OwnClockTearing);
  const auto blind = host::choosePacingFor({host::RateChoice(0), true}, {false, 0});
  CHECK(blind.ok() && blind.value.pacing.kind == render::PacingKind::Fixed && blind.value.pacing.framesPerTick == 1 && blind.value.pacing.minPicturePeriod == 0);
  // Uncapped beats --vrr (no cap), and a system that refuses tearing keeps today's refusal of --vrr.
  const auto uncapped = host::choosePacingFor({host::RateChoice::uncapped(), true, false, true}, {true, kSecond / 240});
  CHECK(uncapped.ok() && uncapped.value.pacing.kind == render::PacingKind::Uncapped && uncapped.value.pacing.minPicturePeriod == 0);
  CHECK(host::tearingRefusal({host::RateChoice(0), true}).find("--vrr") != std::string::npos);
}

// The even rates below a display pacing (render-present.md 5g): the divisors of its pictures to a tick, each a multiple of 60 Hz, largest first, on the display's own period.
static void theRatesBelowADisplayAreItsEvenDivisors() {
  const auto lower = [](std::int64_t hz) {
    const auto choice = host::choosePacingFor({host::RateChoice(0), false}, {true, kSecond / hz});
    CHECK(choice.ok());
    return host::lowerRates(choice.value.pacing);
  };
  const auto at240 = lower(240);
  CHECK(at240.size() == 2 && at240[0].framesPerTick == 2 && at240[1].framesPerTick == 1);
  CHECK(at240[0].framePeriod == 2 * (kSecond / 240) && at240[1].framePeriod == 4 * (kSecond / 240) && at240[0].catchUp && at240[1].catchUp && at240[0].kind == render::PacingKind::Fixed);
  const auto at120 = lower(120), at180 = lower(180), at360 = lower(360);
  CHECK(at120.size() == 1 && at120[0].framesPerTick == 1);
  CHECK(at180.size() == 1 && at180[0].framesPerTick == 1);   // 90 is no multiple of 60
  CHECK(at360.size() == 3 && at360[0].framesPerTick == 3 && at360[1].framesPerTick == 2 && at360[2].framesPerTick == 1);
  CHECK(lower(60).empty() && lower(144).empty() && lower(165).empty());   // one picture to a tick, or Accumulated: nothing below
  CHECK(host::lowerRates(render::uncappedPacing()).empty() && host::lowerRates(render::fixedPacing(4)).size() == 2);
}

// A made-up run of irregular picture intervals, from `low` to `high` ns, the same every time.
std::vector<Nanoseconds> irregularTimes(std::int64_t pictures, Nanoseconds low, Nanoseconds high) {
  std::vector<Nanoseconds> times;
  std::uint64_t seed = 0x2545F4914F6CDD1Dull;
  Nanoseconds now = 5'000'000;
  for (std::int64_t k = 0; k < pictures; ++k) {
    times.push_back(now);
    seed = seed * 6364136223846793005ull + 1442695040888963407ull;
    now += low + static_cast<Nanoseconds>((seed >> 33) % static_cast<std::uint64_t>(high - low + 1));
  }
  return times;
}

// Uncapped: each picture timed by the clock at its own start, intervals of 1 to 5 ms (200 to 1000 pictures a second, 330 on average): the ticks are the time's, exactly, whatever the pictures do.
static void uncappedRunsSixtyTicksASecondAtAnyPictureRate() {
  const auto choice = host::choosePacingFor({host::RateChoice::uncapped(), false, false, true}, {true, 4'166'700});
  CHECK(choice.ok() && choice.value.ownClock() && choice.value.presentation == host::Presentation::OwnClockTearing && choice.value.pacing.kind == render::PacingKind::Uncapped && choice.value.pacing.framePeriod > 0);
  CHECK(!choice.value.pacing.catchUp && !choice.value.unpaced && choice.value.description.find("uncapped") != std::string::npos);
  CHECK(host::describePictures(choice.value.pacing).find("interpolated") != std::string::npos);
  // A minute of pictures: about 60 / 0.007 of them; stop at the first picture past 60 s.
  const std::vector<Nanoseconds> all = irregularTimes(60'000, 1'000'000, 5'000'000);
  std::int64_t inMinute = 0;
  while (inMinute < static_cast<std::int64_t>(all.size()) && all[inMinute] - all[0] < 60 * kSecond) ++inMinute;
  CHECK(inMinute > 5000 && inMinute < 40'000);
  const Counts minute = simulate(choice.value.pacing, inMinute, [&](std::int64_t k) { return all[k]; });
  CHECK(minute.ticks == ticksOwed(minute.span) && minute.ticks >= 3599 && minute.ticks <= 3601);
  CHECK(minute.mostInAPicture == 1 && minute.dropped == 0 && minute.alphaInRange && minute.alphaRisesBetweenTicks);
  CHECK(minute.withoutTick == minute.pictures - minute.ticks && minute.pictures > 4 * minute.ticks);   // many pictures between two ticks
  // The same pacing is the same decisions twice (deterministic).
  const Counts again = simulate(choice.value.pacing, inMinute, [&](std::int64_t k) { return all[k]; });
  CHECK(again.ticks == minute.ticks && again.withoutTick == minute.withoutTick);
}

// Uncapped on a machine slower than the game: pictures 20 to 40 ms apart. The rule "one tick a picture at most" holds: the game slows, no picture steps two ticks; a stall of a second loses its game time.
static void uncappedNeverTicksTwiceInAPicture() {
  const render::Pacing pacing = render::uncappedPacing();
  const std::vector<Nanoseconds> slow = irregularTimes(2000, 20'000'000, 40'000'000);
  const Counts s = simulate(pacing, 2000, [&](std::int64_t k) { return slow[k]; });
  CHECK(s.mostInAPicture == 1 && s.ticks == 2000 && s.dropped == 0 && s.alphaInRange);   // a tick before every picture: the picture rate is below 60, so the game runs at the picture rate
  const Counts stall = simulate(pacing, 8, [](std::int64_t k) { return 1'000'000 + (k < 4 ? k * 4'000'000 : 12'000'000 + 5 * kSecond + (k - 4) * 4'000'000); });
  CHECK(stall.mostInAPicture == 1 && stall.ticks <= 4);   // the 5 s stall is one picture's tick, not 300
}

// Uncapped needs tearing presents. Without them the pacing is the display's own (rate 0), said in the description; with --vrr too it still is not a refusal here (--vrr's own check is the run's).
static void uncappedWithoutTearingFallsBackToTheDisplaysRate() {
  const auto fallback = host::choosePacingFor({host::RateChoice::uncapped(), false, false, false}, {true, 6'944'444});
  CHECK(fallback.ok() && fallback.value.pacing.kind != render::PacingKind::Uncapped && !fallback.value.ownClock() && fallback.value.presentation == host::Presentation::DisplaySync);
  CHECK(fallback.value.pacing.kind == render::PacingKind::Accumulated && fallback.value.pacing.framePeriod == 6'944'444);
  CHECK(fallback.value.description.find("uncapped") != std::string::npos && fallback.value.description.find("tearing") != std::string::npos);
  const auto blind = host::choosePacingFor({host::RateChoice::uncapped(), false, false, false}, {false, 0});   // no compositor timing either: 60 on the own clock
  CHECK(blind.ok() && blind.value.pacing.kind != render::PacingKind::Uncapped && blind.value.ownClock());
  const auto slowDisplay = host::choosePacingFor({host::RateChoice::uncapped(), false, false, false}, {true, 40'000'000});   // a display below 60 Hz: the usual fallback
  CHECK(slowDisplay.ok() && slowDisplay.value.pacing.catchUp);
  const auto noTearingVrr = host::choosePacingFor({host::RateChoice::uncapped(), true, false, false}, {true, 6'944'444});   // --vrr does not change the fallback
  CHECK(noTearingVrr.ok() && !noTearingVrr.value.ownClock() && noTearingVrr.value.pacing.kind == render::PacingKind::Accumulated);
  // With tearing it ignores the display, and --vrr (it is the whole of the pacing).
  const auto withVrr = host::choosePacingFor({host::RateChoice::uncapped(), true, false, true}, {true, 6'944'444});
  CHECK(withVrr.ok() && withVrr.value.pacing.kind == render::PacingKind::Uncapped && withVrr.value.presentation == host::Presentation::OwnClockTearing);
  // A request that does not say tearing is available (the default: unknown until the swap chain says so) is the fallback, not tearing.
  const auto unsaid = host::choosePacingFor({host::RateChoice::uncapped(), false}, {true, 6'944'444});
  CHECK(unsaid.ok() && unsaid.value.pacing.kind == render::PacingKind::Accumulated && !unsaid.value.ownClock());
  // The tearing rule in one place: what asks for the flag, and what is refused without it (uncapped is not: it falls back).
  const host::PacingRequest vrr{host::RateChoice(), true}, ff{host::RateChoice(), false, true}, unc{host::RateChoice::uncapped(), false}, plain{host::RateChoice(90), false};
  CHECK(host::wantsTearing(vrr) && host::wantsTearing(ff) && host::wantsTearing(unc) && !host::wantsTearing(plain));
  CHECK(!host::tearingRefusal(vrr).empty() && !host::tearingRefusal(ff).empty() && host::tearingRefusal(unc).empty() && host::tearingRefusal(plain).empty());
  const host::PacingRequest uncVrr{host::RateChoice::uncapped(), true};   // uncapped beats --vrr: with no tearing it is the display's pacing, not a refusal
  CHECK(host::wantsTearing(uncVrr) && host::tearingRefusal(uncVrr).empty());
  host::PacingRequest vrrWith = vrr;
  vrrWith.tearingAvailable = true;
  CHECK(host::tearingRefusal(vrrWith).empty());
  // Fast-forward paces nothing: it takes no rate, uncapped included.
  CHECK(!host::choosePacingFor({host::RateChoice::uncapped(), false, true}, {false, 0}).ok());
}

// Under Wine or Proton (K10 deck pacing, docs/status/k10/deck-pacing.md 3) a display's rate that is not a multiple of 60 is paced on the program's own clock at the display's period, as `--rate`
// would; the multiples of 60, Windows proper and an explicit rate are untouched, and the report line says why.
static void underWineANonMultipleOfSixtyRunsOnTheOwnClock() {
  const host::RateChoice display;
  const auto wine = [&](Nanoseconds period, bool underWine) { return host::choosePacingFor({display, false, false, false, underWine}, {true, period}); };
  for (const Nanoseconds period : {11'111'100, 11'111'111, 6'944'444, 6'060'606}) {   // 90, 144, 165 Hz
    const auto proton = wine(period, true);
    const auto windows = wine(period, false);
    CHECK(proton.ok() && proton.value.ownClock() && proton.value.presentation == host::Presentation::OwnClock && proton.value.pacing.kind == render::PacingKind::Accumulated);
    CHECK(proton.value.pacing.framePeriod == period && proton.value.pacing.catchUp && !windows.value.pacing.catchUp);   // the display's period, the same pacing as the display-timed one, with the catch-up of the own clock (owner 2026-11-29)
    CHECK(proton.value.description.find("own clock") != std::string::npos && proton.value.description.find("Wine") != std::string::npos);
    CHECK(windows.ok() && !windows.value.ownClock() && windows.value.presentation == host::Presentation::DisplaySync && windows.value.description.find("Wine") == std::string::npos);
    CHECK(proton.value.pacing.kind == windows.value.pacing.kind && proton.value.pacing.framePeriod == windows.value.pacing.framePeriod);
  }
  const auto rateAsked = host::choosePacingFor({host::RateChoice(90), false, false, false, true}, {true, 11'111'100});   // an explicit rate: what --rate 90 is anywhere
  const auto rateAskedHere = host::choosePacingFor({host::RateChoice(90), false, false, false, false}, {true, 11'111'100});
  CHECK(rateAsked.ok() && rateAskedHere.ok() && rateAsked.value.ownClock() && rateAsked.value.description == rateAskedHere.value.description && rateAsked.value.pacing.framePeriod == 11'111'111);
  const auto uncapped = host::choosePacingFor({host::RateChoice::uncapped(), false, false, true, true}, {true, 11'111'100});
  CHECK(uncapped.ok() && uncapped.value.description.find("uncapped") == 0);
}

static void underWineAMultipleOfSixtyKeepsTheDisplaysTiming() {
  for (const Nanoseconds period : {16'666'667, 8'333'333, 5'555'556, 4'166'667}) {   // 60, 120, 180, 240 Hz
    const auto proton = host::choosePacingFor({host::RateChoice(), false, false, false, true}, {true, period});
    const auto windows = host::choosePacingFor({host::RateChoice(), false, false, false, false}, {true, period});
    CHECK(proton.ok() && windows.ok() && !proton.value.ownClock() && proton.value.presentation == host::Presentation::DisplaySync);
    CHECK(proton.value.description == windows.value.description && proton.value.pacing.kind == render::PacingKind::Fixed && proton.value.pacing.framesPerTick == windows.value.pacing.framesPerTick);
  }
  // No timing from the compositor, a variable-refresh panel and a display below 60 Hz keep their own rules under Wine.
  const auto blind = host::choosePacingFor({host::RateChoice(), false, false, false, true}, {false, 0});
  CHECK(blind.ok() && blind.value.description.find("no timing") != std::string::npos);
  const auto vrr = host::choosePacingFor({host::RateChoice(), true, false, true, true}, {true, 6'944'444});
  CHECK(vrr.ok() && vrr.value.presentation == host::Presentation::OwnClockTearing && vrr.value.description.find("Wine") == std::string::npos);
  const auto slow = host::choosePacingFor({host::RateChoice(), false, false, false, true}, {true, 40'000'000});
  CHECK(slow.ok() && slow.value.pacing.catchUp && slow.value.description.find("below 60 Hz") != std::string::npos);
}

// The frame latency (K10 demo race, owner 2026-11-30): auto is 2 under Wine or Proton and 1 on Windows; the ini's 1 or 2 and the command line's win over it, the command line over the ini; the words say where it came from.
static void theFrameLatencyIsDecidedByWhereTheProgramRuns() {
  using host::FrameLatencyRequest;
  using host::FrameLatencySetting;
  using host::FrameLatencySource;
  const FrameLatencyRequest automatic;
  CHECK(automatic.setting == FrameLatencySetting::Auto && automatic.source == FrameLatencySource::Default);
  using rhi::Backend;
  CHECK(host::live::frameLatencyFor(automatic, true, Backend::D3D12).pictures == 2 && host::live::frameLatencyFor(automatic, false, Backend::D3D12).pictures == 1);
  CHECK(host::live::frameLatencyFor(automatic, true, Backend::D3D12).description == "frame latency 2 (auto: under Wine or Proton)" && host::live::frameLatencyFor(automatic, false, Backend::D3D12).description == "frame latency 1 (auto)");
  CHECK(host::live::frameLatencyFor(automatic, false, Backend::Metal).pictures == 2 && host::live::frameLatencyFor(automatic, true, Backend::Metal).pictures == 2);   // the Mac (Metal): 2
  CHECK(host::live::frameLatencyFor(automatic, false, Backend::Metal).description == "frame latency 2 (auto: the Apple GPU's clock governor)");
  CHECK(host::live::frameLatencyFor(automatic, false, Backend::D3D12).pictures == 1);   // Windows (D3D12) is unchanged
  CHECK(host::live::ladderProbesFor(Backend::Metal) && !host::live::ladderProbesFor(Backend::D3D12));   // the rate ladder probes its way up on the Mac only (render-present.md 5g)
  CHECK(host::live::frameLatencyFor({FrameLatencySetting::One, FrameLatencySource::Ini}, false, Backend::Metal).pictures == 1);   // the ini's 1 still wins on the Mac
  CHECK(host::live::frameLatencyFor({FrameLatencySetting::Two, FrameLatencySource::CommandLine}, false, Backend::D3D12).pictures == 2);
  for (const bool underWine : {false, true}) {   // an explicit request is the same wherever the program runs
    const host::FrameLatencyChoice ini1 = host::live::frameLatencyFor({FrameLatencySetting::One, FrameLatencySource::Ini}, underWine, Backend::D3D12);
    const host::FrameLatencyChoice ini2 = host::live::frameLatencyFor({FrameLatencySetting::Two, FrameLatencySource::Ini}, underWine, Backend::D3D12);
    const host::FrameLatencyChoice cli1 = host::live::frameLatencyFor({FrameLatencySetting::One, FrameLatencySource::CommandLine}, underWine, Backend::D3D12);
    const host::FrameLatencyChoice cli2 = host::live::frameLatencyFor({FrameLatencySetting::Two, FrameLatencySource::CommandLine}, underWine, Backend::D3D12);
    CHECK(ini1.pictures == 1 && ini2.pictures == 2 && cli1.pictures == 1 && cli2.pictures == 2);
    CHECK(ini1.description == "frame latency 1 (kamata.ini)" && ini2.description == "frame latency 2 (kamata.ini)");
    CHECK(cli1.description == "frame latency 1 (--frame-latency)" && cli2.description == "frame latency 2 (--frame-latency)");
  }
  CHECK(host::frameLatencySettingNamed("auto") == FrameLatencySetting::Auto && host::frameLatencySettingNamed("1") == FrameLatencySetting::One && host::frameLatencySettingNamed("2") == FrameLatencySetting::Two);
  CHECK(!host::frameLatencySettingNamed("0") && !host::frameLatencySettingNamed("3") && !host::frameLatencySettingNamed("") && !host::frameLatencySettingNamed("Auto"));
}

int main() {
  theFrameLatencyIsDecidedByWhereTheProgramRuns();
  underWineANonMultipleOfSixtyRunsOnTheOwnClock();
  underWineAMultipleOfSixtyKeepsTheDisplaysTiming();
  aDisplayAtAnyRateRunsSixtyTicksASecond();
  ninetyHertzIsNotATickAPicture();
  aCompositorThatLiesAboutNinetyHertzRunsTwoThirdsSpeedUntilTheCheckRejectsIt();
  aRateAskedForRunsSixtyTicksASecond();
  aVariableRefreshPanelRunsSixtyTicksASecondUnderACap();
  theRatesBelowADisplayAreItsEvenDivisors();
  uncappedRunsSixtyTicksASecondAtAnyPictureRate();
  uncappedNeverTicksTwiceInAPicture();
  uncappedWithoutTearingFallsBackToTheDisplaysRate();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
