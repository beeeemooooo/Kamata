// The race-start flyover's clock (src/sim/intro_clock.h, intro_stage.h, docs/behaviour/intro.md): when the end starts and ends for a path of 720 frames with and without a press of Start (the
// counts the oracle's r2b and r4 show: the countdown from record 721 and from record 362), the pose counter of the tick that ends it, the short path that never ends, and what each phase does
// to the race record and asks of the sound driver. The match against the game's own words is `v1_rules_lockstep` and `v1_trace_compare`.
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "core/race_mode.h"
#include "sim/events.h"
#include "sim/intro_clock.h"
#include "sim/intro_fade.h"
#include "sim/intro_stage.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr std::int32_t kOwnersLength = 720;   // the end frame of the owner's race's camera path (entry 469)

// The tick (from 0) at which the clock first returns `phase`, or -1; `pressAt` is the tick a player presses Start in (-1 for none).
std::int32_t firstTickOf(IntroPhase phase, std::int32_t length, std::int32_t pressAt, std::int32_t ticks = 1000) {
  IntroClock clock{};
  for (std::int32_t t = 0; t < ticks; ++t)
    if (stepIntroClock(clock, length, t == pressAt).phase == phase) return t;
  return -1;
}

void theClockEndsAfterItsLengthOrAtAPressOfStart() {
  // No press: the end starts when the incremented counter passes the length less 120 (tick 600), fades 120 ticks and ends at tick 720: the countdown is asked for at the end of that tick, so it runs from record 721.
  CHECK(firstTickOf(IntroPhase::EndStarts, kOwnersLength, -1) == 600);
  CHECK(firstTickOf(IntroPhase::Ended, kOwnersLength, -1) == 720);
  // Start at the tick whose counter is 241: the end starts at once and ends 120 ticks later, the countdown from record 362 (r4).
  CHECK(firstTickOf(IntroPhase::EndStarts, kOwnersLength, 241) == 241);
  CHECK(firstTickOf(IntroPhase::Ended, kOwnersLength, 241) == 361);
  // A press at or after the natural end start changes nothing; one before it wins.
  CHECK(firstTickOf(IntroPhase::Ended, kOwnersLength, 650) == 720);
  CHECK(firstTickOf(IntroPhase::Ended, kOwnersLength, 0) == 120);
}

void thePhasesFollowEachOtherAndTheClockResets() {
  IntroClock clock{};
  std::int32_t fading = 0;
  for (std::int32_t t = 0; t < 600; ++t) CHECK(stepIntroClock(clock, kOwnersLength, false).phase == IntroPhase::Running);
  CHECK(clock.counter == 600 && clock.skip == 0);
  const IntroTick starts = stepIntroClock(clock, kOwnersLength, false);
  CHECK(starts.phase == IntroPhase::EndStarts && starts.poseCounter == 600 && clock.counter == 601 && clock.skip == 1);
  for (;;) {
    const IntroTick tick = stepIntroClock(clock, kOwnersLength, false);
    if (tick.phase == IntroPhase::Ended) {
      // The shot is posed from the counter this tick started with, though the clock has reset its own.
      CHECK(tick.poseCounter == 720 && clock.counter == 0 && clock.skip == 0);
      break;
    }
    CHECK(tick.phase == IntroPhase::Fading && tick.poseCounter == 601 + fading && clock.skip == 2 + fading);
    ++fading;
  }
  CHECK(fading == 119);
  // After the reset a second flyover would start over (a state that went through one is not a state that cannot).
  CHECK(stepIntroClock(clock, kOwnersLength, false).poseCounter == 0);
}

void aShortPathNeverEnds() {
  CHECK(firstTickOf(IntroPhase::EndStarts, 29, 5) == -1);
  CHECK(firstTickOf(IntroPhase::EndStarts, 0, 5) == -1);
  CHECK(firstTickOf(IntroPhase::EndStarts, 30, 5) == 0);   // 30 - 120 is below any counter: the end starts at once
}

struct Flyover {
  std::unique_ptr<SimState> state = std::make_unique<SimState>();
  std::unique_ptr<SimData> data = std::make_unique<SimData>();
  Events events;
  Flyover() {
    data->introLength = kOwnersLength;
    data->sound.enabled = true;
    data->sound.streams.assign(41, StreamExtent{0x100, 0x20});
    StreamState& streams = state->sound.streams;
    streams.slots[0].open = streams.slots[1].open = 1;
    streams.bufferBase = 0x1A0D700;
    streams.bufferSize = 0x100;
    streams.streamId = kNoStream;
    streams.cueLevel = 0xFFFF;
  }
  // One tick of the flyover's stage, with Start pressed by `player` in the tick when `pressed`.
  IntroTick tick(bool pressed = false, std::size_t player = 0) {
    events.clear();
    state->pads[0].pressedButtons = 0;
    state->pads[1].pressedButtons = 0;
    if (pressed) state->pads[player].pressedButtons = kPadStartButton;
    countModeWait(state->race);  // the frame handler's count, which runs before the view driver (race_flow_stage.h)
    stepIntro(*state, *data, events);
    return events.intro.empty() ? IntroTick{IntroPhase::Running, -1} : events.intro.back();
  }
};

void theStageTellsTheRaceWhatTheEndDoes() {
  Flyover f;
  for (int t = 0; t < 241; ++t) CHECK(f.tick().phase == IntroPhase::Running);
  CHECK(f.events.sound.empty() && f.state->sound.ramps[3].active == 0 && f.state->race.modeSeen == 0 && f.state->race.modeWait == 0);

  CHECK(f.tick(true).phase == IntroPhase::EndStarts);
  CHECK(f.state->race.modeWait == kIntroSkipWait);
  CHECK(f.events.sound.empty() && f.state->sound.ramps[3].active == 1 && f.state->sound.ramps[3].target == 0 && f.state->sound.ramps[3].counter == 101);  // 0x299418(3, 100)

  // The cue is made once, 109 ticks later: the tick the original's wait word is 1 (`skip` 110).
  int cues = 0;
  std::int32_t cueSkip = 0;
  for (int t = 0; t < 119; ++t) {
    CHECK(f.tick().phase == IntroPhase::Fading);
    if (!f.events.sound.empty()) {
      ++cues;
      cueSkip = f.state->intro.skip;
      // 0x2A13A0() then 0x2A1118(0x26, 1): the music stops, the cue's stream (id 0x26 is archive entry 0x25, two channels) starts paused
      CHECK(f.events.sound.size() == 2 && std::holds_alternative<StreamDiscStop>(f.events.sound[0]));
      const auto* start = std::get_if<StreamDiscStart>(&f.events.sound[1]);
      CHECK(start != nullptr && start->entry == 0x25 && start->channels == 2 && !start->running && f.state->sound.streams.streamId == 0x26);
    }
  }
  CHECK(cues == 1 && cueSkip == 110);
  CHECK(f.state->race.modeSeen == 0 && f.state->race.frameCounter == 0);

  const IntroTick ended = f.tick();
  CHECK(ended.phase == IntroPhase::Ended && ended.poseCounter == 361);
  CHECK(f.state->race.modeSeen == kModeCountdown && f.state->race.frameCounter == kCountdownStartFrame && f.state->race.modeWait == 0x1E);
}

void theStageOnlyRunsBeforeTheCountdown() {
  Flyover f;
  f.state->race.gameMode = kModeCountdown;
  CHECK(f.tick(true).poseCounter == -1 && f.events.intro.empty() && f.state->intro.counter == 0);
  f.state->race.gameMode = 3;   // a demo's mode: the flyover never runs
  CHECK(f.tick(true).poseCounter == -1 && f.state->intro.counter == 0 && f.state->race.modeWait == 0);
}

void aSecondPlayersStartCountsOnlyInATwoPlayerRace() {
  Flyover one;
  CHECK(one.tick(true, 1).phase == IntroPhase::Running);
  Flyover two;
  two.state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  CHECK(two.tick(true, 1).phase == IntroPhase::EndStarts);
}

void theClockIsPartOfTheEventsHash() {
  Flyover a, b;
  a.tick();
  b.tick();
  CHECK(eventsHash(a.events) == eventsHash(b.events));
  b.events.intro.back().poseCounter += 1;
  CHECK(eventsHash(a.events) != eventsHash(b.events));
  b.events.intro.back().poseCounter -= 1;
  b.events.sound.push_back(StreamDiscStop{});
  CHECK(eventsHash(a.events) != eventsHash(b.events));
}

// Whether all three channels of a fade are `level`.
bool isColour(const IntroFade& fade, std::uint8_t level) { return fade.colour[0] == level && fade.colour[1] == level && fade.colour[2] == level; }

// The fades by tick (docs/behaviour/intro.md 7): the black fade in is by the counter the tick posed by, the white fade by the clock's `skip` before the step.
void theFlyoverFadesFromBlackAndEndsInWhite() {
  IntroClock clock{};
  std::int32_t blackTicks = 0;
  for (std::int32_t t = 0; t < 40; ++t) {
    const IntroTick tick = stepIntroClock(clock, kOwnersLength, false);
    const IntroFades fades = introFades(tick, clock.skip);
    CHECK(fades.layers[1].alpha == 0);
    if (t == 0) CHECK(fades.layers[0].alpha == 127 && isColour(fades.layers[0], 0));
    if (t == 15) CHECK(fades.layers[0].alpha == (30 - 15) * 127 / 30);
    if (t == 29) CHECK(fades.layers[0].alpha == 4);   // 127 / 30
    if (t >= 30) CHECK(fades.layers[0].alpha == 0);
    if (fades.layers[0].alpha > 0) ++blackTicks;
  }
  CHECK(blackTicks == 30);
  // The end: the tick it starts draws no white, the next shows the game's `skip` 1 (alpha 1), the one that finishes it `skip` 120 (alpha 128, opaque).
  IntroClock end{};
  end.counter = 400;
  const IntroTick starts = stepIntroClock(end, kOwnersLength, true);
  CHECK(starts.phase == IntroPhase::EndStarts && introFades(starts, end.skip).layers[1].alpha == 0);
  const IntroTick first = stepIntroClock(end, kOwnersLength, false);
  const IntroFades one = introFades(first, end.skip);
  CHECK(first.phase == IntroPhase::Fading && one.layers[1].alpha == 1 && isColour(one.layers[1], 255));
  std::int32_t last = 0, fadingTicks = 1;
  IntroTick tick = first;
  while (tick.phase != IntroPhase::Ended) {
    tick = stepIntroClock(end, kOwnersLength, false);
    last = introFades(tick, end.skip).layers[1].alpha;
    ++fadingTicks;
    if (tick.phase == IntroPhase::Fading && end.skip == 61) CHECK(last == (60 << 7) / 120);
  }
  CHECK(fadingTicks == 120 && last == 128);
  // A Start pressed in the first ticks leaves both fades on one tick, the black one drawn first.
  IntroClock early{};
  stepIntroClock(early, kOwnersLength, true);
  const IntroTick both = stepIntroClock(early, kOwnersLength, false);
  const IntroFades two = introFades(both, early.skip);
  CHECK(two.layers[0].alpha > 0 && two.layers[1].alpha == 1);
}

}  // namespace

int main() {
  theClockEndsAfterItsLengthOrAtAPressOfStart();
  thePhasesFollowEachOtherAndTheClockResets();
  aShortPathNeverEnds();
  theStageTellsTheRaceWhatTheEndDoes();
  theStageOnlyRunsBeforeTheCountdown();
  aSecondPlayersStartCountsOnlyInATwoPlayerRace();
  theClockIsPartOfTheEventsHash();
  theFlyoverFadesFromBlackAndEndsInWhite();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("intro clock: ok\n");
  return 0;
}
