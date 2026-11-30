#pragma once
// The race's flow, as far as the simulation reads it back (K3 S2, docs/behaviour/rules.md 4): the mode machine of 0x212118 (the countdown, the start, the time limit),
// the recording's input mode (0x216188, 0x2161F8, the start of 0x215EB0) and what the intro's end asks of the race (0x2123E8, 0x213C08; the clock is intro_stage.h). Not ported, K5:
// the pause (the pads held), the results and the end of the race (0x2144C0 beyond what lap_times_stage.h keeps), mode 5's sound fades and the music's stop
// (the music's calls and the countdown's raise of the ramps are race_music_stage.h's, K4 Q4b and Q4c), the playback (input modes 5 to 8) and the two-player recording buffer. Roles are assumed from the arithmetic.
#include <cstdint>

#include "core/race_mode.h"
#include "sim/lap_clock.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/rules_view.h"

namespace kamata::sim {

inline constexpr std::int32_t kCountdownStartFrame = 0xB4, kCountdownGoFrame = 0xB5, kRaceStartFrame = 0x1A4;  // the countdown's first frame, the frame the music is told to go and the sound ramps are raised (race_music_stage.h), the start
inline constexpr std::int32_t kInputRecording = 2, kInputRecordingEnds = 3, kInputIdle = 4, kInputPlayback = 7, kInputPlaybackEnds = 8;
inline constexpr std::int32_t kOnePlayerRecordingLimit = 35999, kTwoPlayerRecordingLimit = 17999;

// The end of the intro camera (0x2123E8 when 0x241158 returns 3): the countdown is asked for, the frame counter is set to where the countdown starts and the
// results wait to a short value. Called by the flyover's clock (intro_stage.h) when its end fade is over.
inline void askForCountdown(Race& race) {
  race.modeSeen = kModeCountdown;  // 0x213C08(1)
  race.frameCounter = kCountdownStartFrame;
  race.modeWait = 0x1E;
}

// 0x212748, between 0x216188 and 0x2090B8: the wait word counts down by one a tick while it is positive (docs/behaviour/race-flow.md 2). Everything that waits in the race reads it:
// the results (mode 5 leaves when it is not positive), the flyover's music (at 1), the pause (it may begin only below 1, and resume sets 30).
inline void countModeWait(Race& race) {
  if (race.modeWait > 0) --race.modeWait;
}

// 0x216188: the recording's input mode follows the game's mode: it starts recording (the one-player buffer's limit) when the race starts and closes it when it ends.
inline void stepRecordingMode(Race& race) {
  if (race.gameMode == kModeStart) {
    race.recordedPlayers = race.playerCount - 1;  // 0x215EB0 with the players less one
    race.recordingLimit = race.playerCount - 1 == 0 ? kOnePlayerRecordingLimit : kTwoPlayerRecordingLimit;
    race.recordingFrame = 0;
    race.recordingStart = 0;
    race.recordedFrames = 0;
    race.silence = 0;
    race.inputMode = kInputRecording;
  } else if (race.gameMode == kModeFinished) {
    race.inputMode = kInputRecordingEnds;
  }
}

// 0x2161F8: the recording's frame counts up while it records and ends at the limit or when the race ends; a playback counts up and ends at the recorded length.
inline void stepRecordingClock(Race& race) {
  if (race.inputMode == kInputRecordingEnds) {
    race.inputMode = kInputIdle;
    race.recordedFrames = race.recordingFrame;
    race.playbackFrame = race.recordingStart;
    return;
  }
  if (race.inputMode < kInputIdle) {
    if (race.inputMode == kInputRecording && (race.recordingFrame += 1, race.recordingLimit <= race.recordingFrame)) {
      race.inputMode = kInputIdle;
      race.recordedFrames = race.recordingFrame;
      race.playbackFrame = race.recordingStart;
    }
    return;
  }
  if (race.inputMode != kInputPlayback) return;
  race.playbackFrame += 1;
  race.playbackCount += 1;
  if (race.recordedFrames <= race.playbackFrame) race.inputMode = kInputPlaybackEnds;
}

// Whether the race is paused (the pause word is set): the host keeps stepping it with the menu's result (`stepRace`'s `choice`) until it resumes or leaves.
inline bool raceIsPaused(const Race& race) { return race.padsHeld != 0; }

// 0x212118's gate: with a pad held the machine returns (the pause), and a mode asked for from outside (`modeSeen` differing from `gameMode`) is taken and goes on to the counters;
// the case of the mode runs only when neither. The one test of it: `stepRaceFlow` and the music's calls (race_music_stage.h) read it here.
inline bool modeMachineRuns(const Race& race) { return !raceIsPaused(race) && race.modeSeen == race.gameMode; }

// 0x212118: one tick of the mode machine. A mode asked for from outside is taken first; the counters count up whatever the mode, the time limit counts down in the modes 2 to 4,
// and a change of mode restarts the mode's own counter.
template <RulesCallees C>
void stepRaceFlow(Race& race, const RulesView& view, C& callees) {
  if (raceIsPaused(race)) return;
  if (!modeMachineRuns(race)) {
    race.gameMode = race.modeSeen;
  } else {
    switch (race.modeSeen) {
      case kModeCountdown:
        if (race.frameCounter >= kRaceStartFrame) {
          race.gameMode = kModeStart;
          callees.engageClutches();  // 0x2042F0
          race.modeWait = 4;
        }
        break;
      case kModeStart:
        race.gameMode = kModeRacing;
        break;
      case kModeRacing:
        if (race.silence == 0 && race.worldCount == 0xF0) callees.requestSound(raceModeOf(race) == core::RaceMode::GrandPrix ? 0x1F48 : 0x10E);
        break;
      case kModeFinished:
        race.gameMode = kModeResults;
        break;
      case kModeResults:
        if (!(race.modeWait > 0)) race.gameMode = kModeAfter;
        break;
      default: break;
    }
  }
  race.frameCounter += 1;
  race.raceClock += 1;
  race.worldCount += 1;
  race.modeSeen = race.gameMode;
  if (static_cast<std::uint32_t>(race.gameMode - kModeStart) < 3u) {
    if (race.timeLimit < 1) {
      race.timeShown = 0;
    } else {
      race.timeLimit -= 1;
      race.timeShown = displayMilliseconds(race.timeLimit, view.timeStep, callees.draw());
    }
  }
  if (race.modePrevious != race.gameMode) race.worldCount = 0;
  race.modePrevious = race.gameMode;
}

}  // namespace kamata::sim
