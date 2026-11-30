#pragma once
// The demo's sound (docs/status/k8/playtest-2.md 1; docs/behaviour/streams.md 9, demo-camera.md 8): what the demo's start `0x218FA8` and the demo wrapper's clock `0x219070` ask of the sound, over the records.
//
// The start, after the set-up `0x213D58` (which starts no music in mode 8): in the title's demo (the class word, hub +0xC, is 0) the track the selector chose is started paused (`0x2A1118(trackChoice + 6, 1)`,
// `demoMusicId`), told to go at once (`0x2A1360`), and the ramps 2 (the music's) and 1 (the clips') are raised in 0x1E frames (`0x299438`). A demo of another class word starts nothing here.
//
// The clock: as the demo turns from playing to its fade out, the ramps 2, 1 and 0 fade in 0x6E frames (`0x299418`); in the fade out, when its counter is at 10, the music stops (`0x2A13A0`) and `0x29A4E0`
// ends the race's sound (`endRaceSound`, replay_sound_stage.h: the replay handler makes the same two calls at the same count). Ours: Start ends Kamata's demo at once (demo_clock.h), with no fade and so none
// of these calls; the host stops the demo's sound then (`RaceSound::restart`).
#include <cstdint>
#include <span>

#include "sim/demo_clock.h"
#include "sim/race_config.h"
#include "sim/race_music_ids.h"
#include "sim/replay_sound_stage.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_report.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_tables.h"

namespace kamata::sim {

// The game's own numbers at the demo's sites; they are the same as the replay's at its sites (`kReplayRampFrames`, `kReplayFadeOutRampFrames`, `kReplayStopFade`), but each site has its own constant.
inline constexpr std::int32_t kDemoRampFrames = 0x1E;          // 0x218FA8's raise of the ramps 2 and 1
inline constexpr std::int32_t kDemoFadeOutRampFrames = 0x6E;   // 0x219070's fade of the ramps 2, 1 and 0
inline constexpr std::int32_t kDemoStopFade = 10;              // the fade out's counter at which 0x219070 ends the sound

// 0x218FA8's calls on the sound, in its order.
template <SoundTables Tables, class PanTable, class Sink>
void startDemoSound(Tables& tables, const RampLevels& levels, std::span<const StreamExtent> extents, const RaceConfig& config, PanTable panTable, Sink&& sink) {
  const std::int32_t id = demoMusicId(config);
  if (id == 0) return;
  startMusicStream(tables, extents, id, true, panTable, sink);
  runMusicStream(tables, sink);
  raiseSoundRamp(tables, levels, 2, kDemoRampFrames);
  raiseSoundRamp(tables, levels, 1, kDemoRampFrames);
}

// What 0x219070 asks of the sound in a tick, from the clock before its step and after it.
struct DemoSoundCalls {
  bool fadeRamps = false;  // the demo turned from playing to the fade out: 0x299418 on the ramps 2, 1 and 0
  bool endSound = false;   // the fade out's counter is at 10: 0x2A13A0, then 0x29A4E0
};

inline DemoSoundCalls demoSoundCalls(const DemoClock& before, const DemoClock& after) {
  using State = DemoClock::State;
  return {.fadeRamps = before.state == State::Playing && after.state == State::FadeOut,
          .endSound = before.state == State::FadeOut && after.state == State::FadeOut && after.counter == kDemoStopFade};
}

// 0x219070's calls on the sound. `report` is the mixer's of the tick (the stop-all's flush reads it).
template <SoundTables Tables, class PanTable, class Sink>
void applyDemoSound(Tables& tables, const RaceSoundRecords& records, const DemoSoundCalls& calls, const SoundReport& report, PanTable panTable, Sink&& sink) {
  if (calls.fadeRamps)
    for (const std::int32_t ramp : {2, 1, 0}) fadeSoundRamp(tables, ramp, kDemoFadeOutRampFrames);
  if (calls.endSound) {
    stopMusicStream(tables, sink);
    endRaceSound(tables, records, report, panTable, sink);
  }
}

}  // namespace kamata::sim
