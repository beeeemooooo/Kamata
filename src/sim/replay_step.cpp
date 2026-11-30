#include "sim/replay_step.h"

#include "sim/pad_input.h"
#include "sim/particle_step.h"
#include "sim/race_flow_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/demo_rules_stage.h"
#include "sim/race_step_detail.h"
#include "sim/replay_sound_stage.h"
#include "sim/state_sound_tables.h"
#include "sim/step.h"

namespace kamata::sim {

using namespace race_step_detail;

namespace {

auto soundSink(Events& events) {
  return [&events](const SoundEvent& event) { events.sound.push_back(event); };
}

}  // namespace

void startReplay(SimState& state, const SimData& data, Events& events, ReplayRun& run, bool fromResults) {
  if (run.playing) throw SimFault("the replay: it is playing already (a second request is the results' choice made twice)");
  if (!run.tape.begun()) throw SimFault("the replay: the tape holds no recording (the race never reached its start)");
  Race& race = state.race;
  state.cars = run.tape.startCars();                // 0x215EB0(_, 5): the pool, and only the pool (stream A, the library's random state, the world and the sound stay)
  race.inputMode = kInputPlayback;                  // the source 6 of 0x215EB0 and the 7 of 0x216408
  race.playbackFrame = race.recordingStart;         // 0x1DC0BEC = 0x1DC0BE0
  race.playbackCount = 0;                           // 0x1DC0BF0
  race.silence = 1;                                 // 0x1DC0BD8: the replay is silent for the pad's vibration (a recording of the race sets it back to 0)
  race.gameMode = kModeStart;                       // 0x1DC0140
  race.modeSeen = kModeStart;                       // 0x1DC0144
  race.frameCounter = kReplayStartFrame;            // 0x1DC0138
  state.sound.carSound.marksEverywhere = 0;         // 0x1E36811 = 0 (0x216408): the cars sound their marks again only from the first new lap
  state.particles = ParticlePool{};                 // 0x208B68
  state.intro = IntroClock{};                       // 0x240F68 clears the flyover's words with the camera's (0x1D691B0, 0x50 bytes)
  if (data.sound.hasTable()) {                      // 0x29A4B8, the ramps and the music (replay_sound_stage.h)
    StateSoundTables tables(state.sound, data.sound);
    startReplaySound(tables, state.sound.course, data.sound.rampLevels, data.sound.streams, race, fromResults, tables.panTable(), soundSink(events));
  }
  state.raceLeft = 0;                               // the handler is the replay's now: the race is not left (the flow's word is the host's, race_outcome.h)
  run.player = ReplayPlayer{kReplayFadingIn, kReplayFadeTicks};   // 0x1DD253C = 0, 0x1DD2540 = 0x78
  run.player.blackIn = fromResults && raceModeOf(race) != core::RaceMode::GrandPrix;   // 0x1DD2548: 0x216408's branch on 0x1DBFCE0 and 0x1DD2544
  run.fill = {replayFadeColour(run.player), kIntroFadeAlphaOne};   // 0x21E968(colour, 0x80): the whole screen in the start's colour
  run.playing = true;
}

void stepReplayHandler(SimState& state, const SimData& data, Events& events, ReplayRun& run, const SoundReport& report) {
  if (!run.playing) throw SimFault("the replay: a tick of the handler with no replay playing");
  Race& race = state.race;
  countModeWait(race);                                // 0x1DC0154 (0x216620's first statement)
  stepParticles(state, data);                         // 0x2090B8
  step(state, data, events, &run.tape);               // 0x2045E8: the players' words come from the tape through their pad slots
  const RulesView view = viewOf(state, data);
  stepDemoRules(state, view);                         // 0x215668
  stepRecordingClock(race);                           // 0x2161F8: the playback's position and its end
  run.signalInput = startSignalInputOf(state, data);  // 0x221528 -> 0x2210C8: its words here, before 0x212118 moves the mode word (replay_step.h)
  const bool start = (state.pads[0].pressedButtons & kPadStartButton) != 0;
  run.fill = replayFade(run.player);                  // 0x21E968: the fill, from the words before the phase's step
  const std::int32_t phaseBefore = run.player.phase;
  stepReplayFlow(run.player, {race.gameMode, race.recordingLimit, race.playbackFrame, start});   // 0x2162A8
  if (data.sound.hasTable()) {                        // 0x2162A8's calls on the sound: the fade-out's ramps, the end of the sound
    StateSoundTables tables(state.sound, data.sound);
    applyReplaySound(tables, {state.sound.course, state.sound.engineVoices, state.sound.carEffects}, replaySoundCalls(phaseBefore, run.player), report,
                     [&data](std::uint32_t i) { return data.sound.pan[i]; }, soundSink(events));   // the flush's pan table, as `stepSoundFlush` passes it
  }
  stepRaceMusic(state, data, events);                 // 0x212118's calls on the music, decided before it counts
  RulesBinding callees(state, data, events);
  stepRaceFlow(race, view, callees);                  // 0x212118
  if (replayIsOver(run)) {                            // 0x216620's end: the game is back at the results (exit word 0x20002), whose leave has run
    run.playing = false;
    state.raceLeft = 1;
  }
}

}  // namespace kamata::sim
