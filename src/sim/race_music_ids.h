#pragma once
// The stream ids a race starts for its music (docs/behaviour/streams.md 9, audio-host.md 3.2), in one place so that the set-up (setup.cpp), the flow's swap to the track
// (race_music_stage.h), the demo's start (demo_sound_stage.h) and the host's list of streams to read from the disc (host/sound_wants.cpp) cannot disagree. A race below the demo's mode
// has music from its set-up; the demo's race has none from the set-up, only the track its own start asks for (docs/status/k8/playtest-2.md 1).
#include <cstdint>
#include "core/race_mode.h"

#include "sim/race.h"
#include "sim/race_config.h"

namespace kamata::sim {

inline constexpr std::int32_t kRaceMusicFirstId = 0x18;   // the first of the course streams (0x2A1118's argument of the set-up: 0x18 + 2 * group + direction)
inline constexpr std::int32_t kRaceTrackFirstId = 6;      // the race's track streams: id 6 + the menu's choice

// The course's stream (the set-up, from the hub's group and direction words).
inline std::int32_t courseMusicId(const RaceConfig& config) { return kRaceMusicFirstId + static_cast<std::int32_t>(config.surfaceWord) * 2 + static_cast<std::int32_t>(config.reverse); }

// The race's track stream (the flow, from the menu's choice, a negative one meaning none); 0: none.
inline std::int32_t trackMusicId(std::int32_t trackChoice) { return trackChoice >= 0 ? kRaceTrackFirstId + trackChoice : 0; }

// The replay's streams (0x216408, replay_sound_stage.h): the win's theme, and the race's track as the replay asks for it: `0x2A1118(trackChoice + 6, 1)` with no test of the choice, so a race with
// no track (-1) asks for stream 5.
inline constexpr std::int32_t kReplayWinMusicId = 0x14;
inline std::int32_t replayTrackMusicId(std::int32_t trackChoice) { return kRaceTrackFirstId + trackChoice; }

// The demo's music (0x218FA8, demo_sound_stage.h): the title's demo (the class word, hub +0xC, is 0) asks for `0x2A1118(trackChoice + 6, 1)` with no test of the choice, which in the demo is the
// selector's ramp word (demo-selector.md 2; the set-up copies it to 0x1DC0B74). A demo of another class word (1: the music player's, which its stream ends) starts none there. 0: none.
inline std::int32_t demoMusicId(const RaceConfig& config) { return config.mode == core::RaceMode::Demo && config.classWord == 0 ? kRaceTrackFirstId + config.trackChoice : 0; }

// The streams a configuration's race starts, its replay's included: 0 for one it does not (the demo's race has only its start's, and a race with no track choice has no track).
struct RaceMusicIds {
  std::int32_t course = 0, track = 0;
  std::int32_t replayWin = 0, replayTrack = 0;
  std::int32_t demo = 0;
};
inline RaceMusicIds raceMusicIds(const RaceConfig& config) {
  if (config.mode >= core::RaceMode::Demo) return {.demo = demoMusicId(config)};
  return {courseMusicId(config), trackMusicId(config.trackChoice), kReplayWinMusicId, replayTrackMusicId(config.trackChoice)};
}

}  // namespace kamata::sim
