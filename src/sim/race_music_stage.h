#pragma once
// What the race's flow asks of the music (K4 Q4b, docs/behaviour/streams.md 9): the calls of the end of the set-up `0x213D58` and of the mode machine `0x212118` into the music's
// functions. The set-up (setup.cpp) stops what played and starts the course's stream paused (id `0x18 + 2 * group + direction`, the hub's words); the flow, a tick at a time,
// tells it to go when the flyover starts (frame 0 of mode 0), again when the countdown is at 0xB5 with more than one car, tells it to go in the mode that follows the countdown, and
// at the frame the race starts (0x1A4) it swaps the course's stream for the race's track (`trackChoice + 6`, the menu's choice; none when it is negative). Observed in r4 against the
// oracle's trace: the go at tick 2511, 2874 and 3114, the stop and start of id 6 at 3113.
//
// The countdown at frame 0xB5 also raises the sound ramps (0x299438 for ramps 3, 2, 0 and 1, in 15 frames, whatever the number of cars; K4 Q4c): the levels of the course's stream
// (ramp 3), the track's (ramp 2), the flyover's cue (ramp 0) and the clips (ramp 1) come from them, so before this the music and the announcer play at level 0.
//
// Mode 5 (the results, K5-A, race-flow.md 4): at its frame 0xB4, with the sound not silenced, the ramps 2 and 1 fade to zero in 0x32 frames unless the race ended by a finish
// (the exit word 0x20003: the results keep the clips) and ramp 0 fades (0x299418); at frame 0xE6 the music stops when the menu's track word (`rampWord`, 0x1DC0044) is not zero.
#include <array>
#include <cstdint>

#include <span>

#include "sim/race_config.h"
#include "sim/race_end.h"
#include "sim/race_flow_stage.h"
#include "sim/race_music_ids.h"
#include "sim/race_record.h"
#include "sim/rules_view.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_tables.h"

namespace kamata::sim {

inline constexpr std::int32_t kCountdownRampFrames = 0xF;  // the frames the countdown's raise of the ramps takes (0x299438's second argument)
inline constexpr std::array<std::int32_t, 4> kCountdownRamps = {3, 2, 0, 1};  // in the order the mode machine raises them

// What the mode machine will ask of the music in this tick, from the state it reads (before `stepRaceFlow` counts and changes anything).
struct RaceMusicCalls {
  bool raiseRamps = false;   // the countdown's raise of the ramps, made before the go
  bool go = false;
  bool swapToTrack = false;  // stop the music and start the race's track, paused
  bool fadeClipRamps = false;  // mode 5: ramps 2 and 1 fade (the end was not a finish)
  bool fadeEndRamp = false;    // mode 5: ramp 0 fades
  bool stopMusic = false;      // mode 5: the music stops
};

inline constexpr std::int32_t kResultsFadeFrame = 0xB4, kResultsStopFrame = 0xE6, kResultsFadeFrames = 0x32;  // mode 5's frames (the mode's own counter, `worldCount`) and the fade's length

inline RaceMusicCalls raceMusicCalls(const Race& race, const RaceEnd& end) {
  RaceMusicCalls calls;
  if (!modeMachineRuns(race)) return calls;  // the original returns, or takes the mode asked for and goes to the counters
  switch (race.modeSeen) {
    case kModeFlyover: calls.go = race.frameCounter == 0; break;
    case kModeCountdown:
      if (race.frameCounter == kCountdownGoFrame) {
        calls.raiseRamps = true;
        calls.go = race.carCount > 1;
      }
      if (race.frameCounter >= kRaceStartFrame) calls.swapToTrack = true;
      break;
    case kModeStart: calls.go = race.trackChoice >= 0; break;
    case kModeResults:
      if (race.silence == 0) {
        if (race.worldCount == kResultsFadeFrame) {
          calls.fadeClipRamps = end.exitCode != kExitFinished;
          calls.fadeEndRamp = true;
        }
        calls.stopMusic = race.rampWord != 0 && race.worldCount == kResultsStopFrame;
      }
      break;
    default: break;
  }
  return calls;
}

// The calls on the sound state (0x299438, 0x2A13A0, 0x2A1118 and 0x2A1360). `race.trackChoice` is the track's index, a menu word (0x1DC0B74).
template <SoundTables Tables, class PanTable, class Sink>
void applyRaceMusic(Tables& tables, const RampLevels& levels, std::span<const StreamExtent> extents, const Race& race, const RaceMusicCalls& calls, PanTable panTable, Sink&& sink) {
  if (calls.raiseRamps)
    for (const std::int32_t ramp : kCountdownRamps) raiseSoundRamp(tables, levels, ramp, kCountdownRampFrames);
  if (calls.go) runMusicStream(tables, sink);
  if (calls.swapToTrack) {
    if (race.trackChoice >= 0) restartMusic(tables, extents, trackMusicId(race.trackChoice), true, panTable, sink);
    else stopMusicStream(tables, sink);
  }
  if (calls.fadeClipRamps) {
    fadeSoundRamp(tables, 2, kResultsFadeFrames);
    fadeSoundRamp(tables, 1, kResultsFadeFrames);
  }
  if (calls.fadeEndRamp) fadeSoundRamp(tables, 0, kResultsFadeFrames);
  if (calls.stopMusic) stopMusicStream(tables, sink);
}

}  // namespace kamata::sim
