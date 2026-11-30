#pragma once
// What the race-start flyover does to the simulation (docs/behaviour/intro.md 2; the sim part of the view driver 0x2123E8 in view 0, with the clock of 0x241158): while the race's
// `gameMode` is 0, once a tick after the rules, the clock steps (intro_clock.h) and by its phase the race is told things:
//   - the end starts: the sound level ramp 3 fades (0x299418(3, 100): `fadeSoundRamp`) and the world's wait word is set to 110;
//   - the wait word, which the original counts down by one a tick, reaches 1 (110 ticks after the end started): the music is stopped and the cue 0x26 starts, paused (0x2A13A0(), 0x2A1118(0x26, 1):
//     `stopMusicStream`, `startMusicStream`; with no table of sounds the music is not touched);
//   - the fade is over: the countdown is asked for (`askForCountdown`; the pads' enabling, 0x20F748, writes two words of the pad table, +0x7A and +0x80, that no function of the pad driver or the tree reads: assumed, not ported).
// The sound calls are made on the sound state (sound_stream_flow.h, sound_ramp_stage.h) and give the music's events to the tick's `Events` (D664); the camera's pose is the view's (it reads
// `Events::intro`).
#include <cstdint>
#include "core/race_mode.h"

#include "sim/events.h"
#include "sim/pad_input.h"
#include "sim/intro_clock.h"
#include "sim/race_flow_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_stream_flow.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

inline constexpr std::int32_t kIntroSkipWait = 110;                    // the wait word the end sets (0x6E); it counts down a tick, so `skip` is this when the word is 1
inline constexpr std::int32_t kIntroRampFade = 100, kIntroRamp = 3;    // the ramp the end fades (0x299418's arguments)
inline constexpr std::int32_t kIntroCue = 0x26, kIntroCueFlag = 1;     // the cue the wait's last tick starts (0x2A1118's arguments)

// Whether a player pressed Start this tick: player 0, and in a two-player race player 1 too.
inline bool introStartPressed(const SimState& state) {
  if ((state.pads[0].pressedButtons & kPadStartButton) != 0) return true;
  return raceModeOf(state.race) == core::RaceMode::TwoPlayers && (state.pads[1].pressedButtons & kPadStartButton) != 0;
}

inline void stepIntro(SimState& state, const SimData& data, Events& events) {
  Race& race = state.race;
  if (!inFlyover(race)) return;
  StateSoundTables tables(state.sound, data.sound);
  const auto sink = [&events](const SoundEvent& event) { events.sound.push_back(event); };
  const IntroTick tick = stepIntroClock(state.intro, data.introLength, introStartPressed(state));
  events.intro.push_back(tick);
  if (tick.phase == IntroPhase::EndStarts) {
    fadeSoundRamp(tables, kIntroRamp, kIntroRampFade);
    race.modeWait = kIntroSkipWait;
  }
  // The original compares the wait word with 1 on every tick of the flyover; the frame handler counts it (`countModeWait`), so it is the word's own value.
  if (race.modeWait == 1 && data.sound.hasTable()) {
    restartMusic(tables, data.sound.streams, kIntroCue, kIntroCueFlag != 0, tables.panTable(), sink);
  }
  if (tick.phase == IntroPhase::Ended) askForCountdown(race);
}

}  // namespace kamata::sim
