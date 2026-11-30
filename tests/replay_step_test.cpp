// The game's replay in the simulation (K6 M3a, src/sim/replay_tape.h, replay_flow_stage.h, replay_step.h): the tape the recorder keeps, the restore, the playback's pad words and the handler's
// phase. The comparison with the oracle's replay is the V1 lockstep of the recordings `k6-replay*` (tests/v1/trace_lockstep.cpp with --replay); here the parts that need no disc.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "check.h"
#include "core/race_mode.h"
#include "sim/bound_tree.h"
#include "sim/pad_slot.h"
#include "sim/demo_rules_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/race_run.h"
#include "sim/race_step.h"
#include "sim/replay_flow_stage.h"
#include "sim/replay_sound_stage.h"
#include "sim/replay_step.h"
#include "sim/state_sound_tables.h"
#include "sim/replay_tape.h"
#include "sim/sound_flush_stage.h"
#include "sim/sound_state_open.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

template <class F>
bool refuses(F&& action) {
  try {
    action();
  } catch (const SimFault&) {
    return true;
  }
  return false;
}

struct Fixture {
  std::unique_ptr<SimState> state = std::make_unique<SimState>();
  std::unique_ptr<SimData> data = std::make_unique<SimData>();
  Events events;
  Fixture() {
    state->race.playerList[0] = state->race.playerList[1] = poolCarRef(0);
    state->status[0].index = -1;
    data->course.ring = 100;
    data->atanTable.assign(16384, 0.0f);
    data->course.nodes.resize(1);
    data->course.segments.resize(1);
    data->course.lanes.resize(1);
  }
};

void theTapeKeepsThePoolAndTheWordsPerPlayer() {
  Fixture w;
  ReplayTape tape;
  CHECK(!tape.begun());
  CHECK(refuses([&] { tape.at(0, 0); }));  // nothing was recorded
  w.state->cars[3].lap = 7;
  tape.begin(w.state->cars);
  CHECK(tape.begun() && tape.startCars()[3].lap == 7);
  w.state->cars[3].lap = 9;  // the pool goes on: the tape's copy does not
  CHECK(tape.startCars()[3].lap == 7);
  tape.store(0, 0, 0x0700);
  CHECK(refuses([&] { tape.store(0, 2, 0x0701); }));  // a frame skipped: refused, not a zero
  tape.store(0, 1, 0x0701);
  tape.store(1, 0, 0x0102);
  tape.store(0, 0, 0x0702);  // an earlier frame is an overwrite
  CHECK(tape.length(0) == 2 && tape.length(1) == 1);
  CHECK(tape.at(0, 0) == 0x0702 && tape.at(0, 1) == 0x0701 && tape.at(1, 0) == 0x0102);
  CHECK(refuses([&] { tape.at(0, 2); }));       // a word the recording never wrote
  CHECK(refuses([&] { tape.at(2, 0); }));       // a third player
  CHECK(refuses([&] { tape.store(0, kOnePlayerRecordingLimit, 1); }));  // past the limit of one player's recording
  CHECK(refuses([&] { tape.store(0, -1, 1); }));
  tape.begin(w.state->cars);  // a new recording empties the buffers
  CHECK(tape.length(0) == 0 && tape.length(1) == 0);
}

void theRecordersStartTickCopiesThePoolBeforeTheTreeAndTheSourceStoresTheWords() {
  Fixture w;
  ReplayTape tape;
  w.state->race.gameMode = kModeStart;
  w.state->race.playerCount = 1;
  w.state->cars[0].lap = 5;
  stepRaceBeforeTree(*w.state, *w.data, &tape);
  CHECK(tape.begun() && tape.startCars()[0].lap == 5);
  CHECK(w.state->race.inputMode == kInputRecording && w.state->race.recordingFrame == 0);
  // the tree stores the live word of each tick through the pad source (the tick's own bound function here)
  BoundTree tree(*w.state, *w.data, w.events, &tape);
  w.state->words.livePad[0] = 0x0700;
  tree.padSource(0);
  w.state->race.recordingFrame = 1;
  w.state->words.livePad[0] = 0x0703;
  tree.padSource(0);
  CHECK(tape.length(0) == 2 && tape.at(0, 0) == 0x0700 && tape.at(0, 1) == 0x0703);
  CHECK(w.events.recordedPads.size() == 2);  // the events are as before: the tape adds to them, it does not replace them
  // a race given no tape does not begin one
  Fixture other;
  other.state->race.gameMode = kModeStart;
  other.state->race.playerCount = 1;
  stepRaceBeforeTree(*other.state, *other.data);
  CHECK(other.state->race.inputMode == kInputRecording);
}

void thePlaybackReadsThePlayersWordFromTheTape() {
  Fixture w;
  ReplayTape tape;
  tape.begin(w.state->cars);
  for (std::int32_t frame = 0; frame < 4; ++frame) tape.store(0, frame, 0);
  tape.store(0, 4, 0x0A0B);
  BoundTree tree(*w.state, *w.data, w.events, &tape);
  w.state->race.inputMode = kInputPlayback;
  w.state->race.playbackFrame = 4;
  tree.padSource(0);
  CHECK(tree.playerPadWord(0) == 0x0A0B);
  w.state->race.playbackFrame = 5;  // beyond what was recorded
  tree.padSource(0);
  CHECK(refuses([&] { (void)tree.playerPadWord(0); }));
  BoundTree without(*w.state, *w.data, w.events);
  w.state->race.playbackFrame = 4;
  without.padSource(0);
  CHECK(refuses([&] { (void)without.playerPadWord(0); }));  // a tick given no tape cannot play one
}

void theRestoreBringsBackThePoolAndNothingElse() {
  Fixture w;
  ReplayRun run;
  CHECK(refuses([&] { startReplay(*w.state, *w.data, w.events, run, true); }));  // no recording
  w.state->cars[0].lap = 1;
  w.state->cars[13].lap = 2;
  run.tape.begin(w.state->cars);
  w.state->cars[0].lap = 6;
  w.state->cars[13].lap = 8;
  w.state->words.randomFirst = 1234;
  w.state->libraryRandom = 5678;
  w.state->race.raceClock = 4321;
  w.state->race.lapMilliseconds[0] = 777;
  w.state->race.recordingStart = 0;
  w.state->race.recordedFrames = 100;
  w.state->race.recordingLimit = 35999;
  w.state->race.gameMode = kModeResults;
  w.state->race.silence = 0;
  w.state->raceLeft = 1;
  w.state->particles.cursors.smallRing = 9;
  w.state->intro.counter = 12;
  w.state->sound.carSound.marksEverywhere = 1;
  startReplay(*w.state, *w.data, w.events, run, true);
  CHECK(run.playing && run.player.phase == kReplayFadingIn && run.player.fade == kReplayFadeTicks);
  CHECK(w.state->cars[0].lap == 1 && w.state->cars[13].lap == 2);                   // the pool
  CHECK(w.state->words.randomFirst == 1234 && w.state->libraryRandom == 5678);       // stream A and the library's random state stay
  CHECK(w.state->race.raceClock == 4321 && w.state->race.lapMilliseconds[0] == 777);  // the world stays
  CHECK(w.state->race.inputMode == kInputPlayback && w.state->race.playbackFrame == 0 && w.state->race.playbackCount == 0);
  CHECK(w.state->race.silence == 1 && w.state->race.gameMode == kModeStart && w.state->race.modeSeen == kModeStart && w.state->race.frameCounter == kReplayStartFrame);
  CHECK(w.state->raceLeft == 0 && w.state->particles.cursors.smallRing == 0 && w.state->intro.counter == 0 && w.state->sound.carSound.marksEverywhere == 0);
  CHECK(refuses([&] { startReplay(*w.state, *w.data, w.events, run, true); }));  // the choice made twice
}

void theHandlersLastTickHandsTheGameBackToTheResults() {
  Fixture w;
  ReplayRun run;
  run.tape.begin(w.state->cars);
  w.state->raceLeft = 1;
  startReplay(*w.state, *w.data, w.events, run, true);
  run.player = ReplayPlayer{kReplayFadingOut, 1};   // the fade out has one tick left
  stepReplayHandler(*w.state, *w.data, w.events, run, SoundReport{});
  CHECK(!run.playing && replayIsOver(run) && w.state->raceLeft == 1);
  CHECK(refuses([&] { stepReplayHandler(*w.state, *w.data, w.events, run, SoundReport{}); }));
}

// K8 RP: the handler's fill (0x216408, 0x216620). The analysis replay and every replay of a Grand Prix start white; the results' REPLAY outside a Grand Prix starts black. The start fills the screen at 0x80;
// each tick draws, from the words before its step, the fade in (counter * 0x7F / 0x78) and the fade out to black (0x7F - that).
void theFadeIsTheHandlers() {
  const auto colourOf = [](bool fromResults, kamata::core::RaceMode mode) {
    Fixture w;
    ReplayRun run;
    run.tape.begin(w.state->cars);
    w.state->race.raceMode = static_cast<std::int32_t>(mode);
    startReplay(*w.state, *w.data, w.events, run, fromResults);
    CHECK(run.fill.alpha == kIntroFadeAlphaOne);
    return run.fill.colour[0];
  };
  CHECK(colourOf(false, kamata::core::RaceMode::GrandPrix) == 255 && colourOf(false, kamata::core::RaceMode::TimeAttack) == 255);   // the analysis replay
  CHECK(colourOf(true, kamata::core::RaceMode::GrandPrix) == 255 && colourOf(true, kamata::core::RaceMode::TimeAttack) == 0);       // the results' choice
  ReplayPlayer p{kReplayFadingIn, kReplayFadeTicks, false};
  CHECK(replayFade(p).alpha == 0x7F && replayFade(p).colour[1] == 255);
  p.fade = 60;
  CHECK(replayFade(p).alpha == 60 * 0x7F / 0x78);
  p.phase = kReplayPlaying;
  CHECK(replayFade(p).alpha == 0);
  p.phase = kReplayFadingOut;
  p.fade = kReplayFadeTicks;
  CHECK(replayFade(p).alpha == 0 && replayFade(p).colour[0] == 0);
  p.fade = 1;
  CHECK(replayFade(p).alpha == 0x7F - 0x7F / 0x78);
  Fixture w;   // a tick draws the fill of the words before its step
  ReplayRun run;
  run.tape.begin(w.state->cars);
  startReplay(*w.state, *w.data, w.events, run, false);
  stepReplayHandler(*w.state, *w.data, w.events, run, SoundReport{});
  CHECK(run.fill.alpha == 0x7F && run.fill.colour[2] == 255 && run.player.fade == kReplayFadeTicks - 1);
}

void theTickRoutesTheRequestAndAPlayingReplayToTheirHandlers() {
  Fixture w;
  PadSetups setups{};
  TickInput input;
  input.replayRequested = true;
  CHECK(refuses([&] { stepRaceTick(*w.state, *w.data, setups, input, std::nullopt, w.events); }));  // asked with no replay record to play from
  ReplayRun run;
  input.replay = &run;
  CHECK(refuses([&] { stepRaceTick(*w.state, *w.data, setups, input, std::nullopt, w.events); }));  // no recording on the tape
  run.tape.begin(w.state->cars);
  stepRaceTick(*w.state, *w.data, setups, input, std::nullopt, w.events);
  CHECK(run.playing && w.state->race.inputMode == kInputPlayback && w.state->race.frameCounter == kReplayStartFrame);  // the request was the tick
  input.replayRequested = false;
  stepRaceTick(*w.state, *w.data, setups, input, std::nullopt, w.events);
  CHECK(run.playing && w.state->race.playbackFrame == 0 + 1 && w.state->race.frameCounter == kReplayStartFrame + 1);   // a tick of the handler: the clock counted, the mode machine ran
}

void theRulesOfTheReplayAskForTheEndAndMarkTheLaps() {
  Fixture w;
  RulesData rules{};
  const RulesView view{rules, {1000, 100, false, {}}, 0.0f, 0.0f};
  Race& race = w.state->race;
  race.playerCount = 1;
  race.playerList[0] = poolCarRef(0);
  race.lapThreshold = 1;
  race.gameMode = kModeRacing;
  race.modeSeen = kModeRacing;
  w.state->cars[0].lap = 1;
  w.state->cars[0].segmentKey = 900;   // inside the first lap
  stepDemoRules(*w.state, view);
  CHECK(w.state->cars[0].lap == 1 && race.modeSeen == kModeRacing && w.state->sound.carSound.marksEverywhere == 0);
  w.state->cars[0].segmentKey = 1500;  // the key passes lap x ring: the lap counts up, beyond the race's laps
  stepDemoRules(*w.state, view);
  CHECK(w.state->cars[0].lap == 2 && race.modeSeen == kModeFinished && w.state->sound.carSound.marksEverywhere == 1);
  race.modeSeen = kModeRacing;  // the game's mode already 4 or more: not asked again
  race.gameMode = kModeFinished;
  w.state->cars[0].segmentKey = 2500;
  stepDemoRules(*w.state, view);
  CHECK(w.state->cars[0].lap == 3 && race.modeSeen == kModeRacing);
  // the computer-driven cars take the checkpoint step alone
  race.playerCount = 0;
  race.computerCount = 1;
  race.computerList[0] = poolCarRef(1);
  race.modeSeen = kModeRacing;
  w.state->cars[1].lap = 1;
  w.state->cars[1].segmentKey = 1500;
  stepDemoRules(*w.state, view);
  CHECK(w.state->cars[1].lap == 2 && race.modeSeen == kModeRacing);
  // the two-player race's leader is written first (a tie is the second player's)
  race.raceMode = 6;
  race.playerCount = 2;
  race.computerCount = 0;
  race.playerList[1] = poolCarRef(2);
  w.state->cars[0].rank = 3;
  w.state->cars[2].rank = 2;
  w.state->cars[2].lap = 1;
  w.state->cars[2].segmentKey = 0;
  stepDemoRules(*w.state, view);
  CHECK(race.leaderPlayer == 1);
  w.state->cars[0].rank = 1;
  stepDemoRules(*w.state, view);
  CHECK(race.leaderPlayer == 0);
  race.playerCount = 1;
  CHECK(refuses([&] { stepDemoRules(*w.state, view); }));  // a two-player race with one player
}

void theHandlersPhaseFadesInPlaysFadesOutAndEnds() {
  ReplayPlayer p{kReplayFadingIn, kReplayFadeTicks};
  ReplayFlowInputs in{kModeRacing, 35999, 0, false};
  for (int t = 0; t < kReplayFadeTicks - 1; ++t) CHECK(stepReplayFlow(p, in) == kReplayFadingIn);
  CHECK(stepReplayFlow(p, in) == kReplayPlaying && p.fade == 0);   // the counter reached 0 after 0x78 ticks
  in.playbackFrame = 1000;
  CHECK(stepReplayFlow(p, in) == kReplayPlaying);
  in.recordingLimit = 1000 + 0x78;  // 120 ticks to the limit: the fade out starts below 0x79
  CHECK(stepReplayFlow(p, in) == kReplayFadingOut && p.fade == kReplayFadeTicks);
  int ticks = 0;
  while (stepReplayFlow(p, in) != kReplayOver) CHECK(++ticks < 200);
  CHECK(ticks == kReplayFadeTicks - 1 && p.fade == 0);
  // the other two ways to leave the playback: the game's phase reaching 4, and Start
  ReplayPlayer q{kReplayPlaying, 0};
  CHECK(stepReplayFlow(q, {kModeFinished, 35999, 5, false}) == kReplayFadingOut);
  ReplayPlayer r{kReplayPlaying, 0};
  CHECK(stepReplayFlow(r, {kModeRacing, 35999, 5, true}) == kReplayFadingOut);
  ReplayPlayer s{kReplayPlaying, 0};
  CHECK(stepReplayFlow(s, {kModeRacing, 35999, 5, false}) == kReplayPlaying);
}

void aReplayTickNeedsAPlayingReplay() {
  Fixture w;
  ReplayRun run;
  CHECK(refuses([&] { stepReplayHandler(*w.state, *w.data, w.events, run, SoundReport{}); }));
}

// K8 RP: the replay's sound (replay_sound_stage.h). The start's stream: with the menu's track word 0 only the results' choice starts the track; otherwise the win's theme for a first place.
void theReplaysMusicIsTheTrackOrTheWin() {
  Race race{};
  race.trackChoice = 2;
  race.rampWord = 0;
  CHECK(replayMusicId(race, false) == kNoStream && replayMusicId(race, true) == kRaceTrackFirstId + 2);
  race.rampWord = 1;
  race.finishRank[0] = 0;
  CHECK(replayMusicId(race, false) == kReplayWinMusicId && replayMusicId(race, true) == kReplayWinMusicId);
  race.finishRank[0] = 3;
  CHECK(replayMusicId(race, false) == kRaceTrackFirstId + 2);
}

// 0x2162A8: the ramps fade once, as the phase turns to the fade out; the sound ends once, at the fade's counter 10 (110 ticks later).
void theFadeOutFadesTheRampsThenEndsTheSound() {
  ReplayPlayer p{kReplayPlaying, 0};
  std::int32_t fades = 0, ends = 0, endTick = -1;
  for (std::int32_t tick = 0; tick < 200 && p.phase != kReplayOver; ++tick) {
    const std::int32_t before = p.phase;
    stepReplayFlow(p, {kModeRacing, 1000, tick == 0 ? 1000 : 0, false});   // the first tick is within the recording's last 0x79: the fade out begins
    const ReplaySoundCalls calls = replaySoundCalls(before, p);
    fades += calls.fadeRamps ? 1 : 0;
    if (calls.endSound) {
      ++ends;
      endTick = tick;
    }
  }
  CHECK(fades == 1 && ends == 1 && endTick == kReplayFadeTicks - kReplayStopFade);
}

// 0x29A4B8, 0x2A06B8, 0x2965D8 and 0x29B580 over the records.
void theStartAndTheEndSetTheSoundsRecords() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  StateSoundTables tables(state->sound, data->sound);
  state->sound.ramps[1].active = 1;
  state->sound.ramps[3].active = 1;
  enterReplaySound(tables, state->sound.course, data->sound.rampLevels);
  CHECK(state->sound.course.soundMode == kSoundModeReplay && state->sound.ramps[1].active == 0 && state->sound.ramps[3].active == 1);   // only the ramps 0 to 2 stop

  state->sound.requestSlots[5].inUse = 1;
  state->sound.globals.queueStart = 6;
  state->sound.globals.queueEnd = 6;
  clearSoundRequests(tables);
  CHECK(state->sound.requestSlots[5].inUse == 0 && state->sound.globals.queueStart == 0 && state->sound.globals.queueEnd == 0);
  CHECK(state->sound.globals.soundId == -1 && state->sound.globals.idleTicks == 0xFFFF && state->sound.globals.waitWord == 0xFFFF);

  state->sound.engineVoices[1][7].set = 1;
  state->sound.engineVoices[1][7].held = {3, 4};
  state->sound.engineVoices[0][2].state[9] = kPartStarted;
  state->sound.carEffects.passing[2].car = 5;
  releaseCarVoices(tables, state->sound.engineVoices, state->sound.carEffects);
  CHECK(state->sound.engineVoices[1][7].set == -1 && state->sound.engineVoices[1][7].held[1] == 0 && state->sound.engineVoices[0][2].state[9] == kPartIdle);
  CHECK(state->sound.carEffects.passing[2].car == -1 && state->sound.carEffects.passing[0].car == -1);

  state->sound.voices[30].locked = 1;   // a locked voice is neither keyed off nor freed
  std::int32_t keyOffs = 0;
  bool lockedKeyed = false;
  const auto pan = [&data](std::uint32_t i) { return data->sound.pan[i]; };
  stopAllVoices(tables, SoundReport{}, pan, [&](const SoundEvent& event) {
    if (const auto* key = std::get_if<VoiceKey>(&event); key != nullptr && !key->on) {
      ++keyOffs;
      lockedKeyed = lockedKeyed || key->voice == 30;
    }
  });
  CHECK(keyOffs == kVoiceCount - 1 && !lockedKeyed && state->sound.voices[0].slot == kVoiceSlotFree);
}

// The stop-all's own flush (0x294000, its commands dropped): a voice keyed on earlier in the tick is not keyed on again by the next tick's flush.
void theStopAllFlushesWhatTheTickAskedFirst() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  StateSoundTables tables(state->sound, data->sound);
  const auto pan = [&data](std::uint32_t i) { return data->sound.pan[i]; };
  state->sound.voices[4].key = kKeyOn;   // what the cars' sound asked this tick, before 0x2162A8
  std::int32_t keyOnsDuringStop = 0;
  stopAllVoices(tables, SoundReport{}, pan, [&](const SoundEvent& event) {
    if (const auto* key = std::get_if<VoiceKey>(&event); key != nullptr && key->on) ++keyOnsDuringStop;
  });
  std::int32_t keyOnsNextTick = 0;
  flushSound(tables, SoundReport{}, pan, [&](const SoundEvent& event) {
    if (const auto* key = std::get_if<VoiceKey>(&event); key != nullptr && key->on) ++keyOnsNextTick;
  });
  CHECK(keyOnsDuringStop == 0 && keyOnsNextTick == 0);   // dropped by the stop-all, and not sent by the next flush
}

// The replay's sound through `startReplay` and `stepReplayHandler` over a state the set-up opened: the start's mode and track (paused), the end's music stop and key-offs at the fade's 10.
void theReplaysSoundRunsThroughTheHandler() {
  Fixture w;
  w.data->sound.enabled = true;
  w.data->sound.streams.assign(0x30, StreamExtent{0, 1});
  openSoundState(w.state->sound, w.data->sound);
  ReplayRun run;
  run.tape.begin(w.state->cars);
  w.state->race.rampWord = 0;
  w.state->race.trackChoice = 0;
  startReplay(*w.state, *w.data, w.events, run, true);   // the results' choice with the menu's track word 0: the race's track
  bool trackStarted = false;
  for (const SoundEvent& event : w.events.sound)
    if (const auto* start = std::get_if<StreamDiscStart>(&event); start != nullptr && start->entry == static_cast<std::uint32_t>(kRaceTrackFirstId - 1) && !start->running) trackStarted = true;
  CHECK(w.state->sound.streams.bufferBase != 0);   // the set-up's disc buffer: the start is not skipped
  CHECK(w.state->sound.course.soundMode == kSoundModeReplay && trackStarted);
  w.events.sound.clear();
  run.player = ReplayPlayer{kReplayFadingOut, kReplayStopFade + 1};   // this tick's step brings the fade's counter to 10
  stepReplayHandler(*w.state, *w.data, w.events, run, SoundReport{});
  std::int32_t keyOffs = 0;
  for (const SoundEvent& event : w.events.sound)
    if (const auto* key = std::get_if<VoiceKey>(&event); key != nullptr && !key->on) ++keyOffs;
  CHECK(w.state->sound.course.soundMode == kSoundModeEnded && keyOffs > 0 && w.state->sound.globals.soundId == -1);
}

}  // namespace

int main() {
  theTapeKeepsThePoolAndTheWordsPerPlayer();
  theRecordersStartTickCopiesThePoolBeforeTheTreeAndTheSourceStoresTheWords();
  thePlaybackReadsThePlayersWordFromTheTape();
  theRestoreBringsBackThePoolAndNothingElse();
  theHandlersLastTickHandsTheGameBackToTheResults();
  theFadeIsTheHandlers();
  theTickRoutesTheRequestAndAPlayingReplayToTheirHandlers();
  theRulesOfTheReplayAskForTheEndAndMarkTheLaps();
  theHandlersPhaseFadesInPlaysFadesOutAndEnds();
  aReplayTickNeedsAPlayingReplay();
  theReplaysMusicIsTheTrackOrTheWin();
  theFadeOutFadesTheRampsThenEndsTheSound();
  theStartAndTheEndSetTheSoundsRecords();
  theStopAllFlushesWhatTheTickAskedFirst();
  theReplaysSoundRunsThroughTheHandler();
  if (g_failures == 0) std::printf("replay step: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
