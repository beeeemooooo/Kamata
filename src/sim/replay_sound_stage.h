#pragma once
// The replay's sound (K8 RP, D1127): what the replay's start `0x216408` and the handler's phase step `0x2162A8` ask of the sound, over the records.
//
// The start, after the cars are restored: `0x29A4B8` (the sound's mode byte to 1, the ramps 0 to 2 stopped, every ramp at its level), the ramps raised in 0x1E frames (ramp 2, the music's,
// only when the menu's track word `rampWord` is not 0; then 1 and 0), and the music started paused: with `rampWord` 0 only for the results' REPLAY choice (0x1DD2544), the race's track;
// otherwise the win's theme (stream 0x14) when the player finished first (0x1DC09F4, `Race::finishRank[0]`), else the race's track. The race's flow, which the handler runs, tells it to go
// (mode 2: `raceMusicCalls`). The byte 0x1E373D0 the start also clears is the second player's `listenerSet`, the front end's (`External`, sound_record.h): not written here.
//
// The handler: as the phase turns to the fade out, the ramps 2, 1 and 0 fade in 0x6E frames (0x299418); when the fade's counter is at 10, the music stops (0x2A13A0) and `0x29A4E0` ends the
// race's sound: the mode byte to 0xFF, the announcer's requests cleared (0x2A06B8), the voices stopped (0x29FE18: the stop-all 0x2965D8, then the cars' voices released, 0x29B580).
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/car_effect_state.h"
#include "sim/engine_bank.h"
#include "sim/race_music_ids.h"
#include "sim/race_record.h"
#include "sim/replay_flow_stage.h"
#include "sim/sound_channel.h"
#include "sim/sound_event.h"
#include "sim/sound_flush_stage.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_record.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice.h"
#include "sim/sound_voice_stage.h"
#include "sim/sound_voice_stop.h"

namespace kamata::sim {

inline constexpr std::int8_t kSoundModeReplay = 1, kSoundModeEnded = -1;  // 0x1E37440: 1 from 0x29A4B8 (as the two-player split mixes), 0xFF from 0x29A4E0
inline constexpr std::int32_t kReplayRampFrames = 0x1E, kReplayFadeOutRampFrames = 0x6E;
inline constexpr std::int32_t kReplayStopFade = 10;                       // the fade-out's counter at which the handler ends the sound (0x2162A8)
inline constexpr std::int32_t kStoppedRamps = 3;                          // 0x29F2E0: the ramps 0 to 2 lose their active byte (0x294D00)

// 0x29A4B8: the mode byte to 1; `0x29F2E0` stops the ramps 0 to 2 where they are (and clears the pause's byte 0x1E37441, which nothing reads: race_pause_stage.h); `0x29A3F0` sets every ramp
// at its level.
template <SoundTables Tables>
void enterReplaySound(Tables& tables, SoundCourse& course, const RampLevels& levels) {
  course.soundMode = kSoundModeReplay;
  for (std::int32_t ramp = 0; ramp < kStoppedRamps; ++ramp) tables.ramp(ramp).active = 0;
  resetSoundRamps(tables, levels);
}

// The stream `0x216408` starts (paused), none when it starts nothing (the ids: race_music_ids.h, which the host reads them from too).
inline std::int32_t replayMusicId(const Race& race, bool fromResults) {
  const std::int32_t track = replayTrackMusicId(race.trackChoice);
  if (race.rampWord == 0) return fromResults ? track : kNoStream;
  return race.finishRank[0] == 0 ? kReplayWinMusicId : track;
}

// 0x216408's calls on the sound, in its order.
template <SoundTables Tables, class PanTable, class Sink>
void startReplaySound(Tables& tables, SoundCourse& course, const RampLevels& levels, std::span<const StreamExtent> extents, const Race& race, bool fromResults, PanTable panTable,
                      Sink&& sink) {
  enterReplaySound(tables, course, levels);
  if (race.rampWord != 0) raiseSoundRamp(tables, levels, 2, kReplayRampFrames);
  raiseSoundRamp(tables, levels, 1, kReplayRampFrames);
  raiseSoundRamp(tables, levels, 0, kReplayRampFrames);
  if (const std::int32_t id = replayMusicId(race, fromResults); id != kNoStream) startMusicStream(tables, extents, id, true, panTable, sink);
}

// What 0x2162A8 asks of the sound in a tick, from the phase before its step and the words after it.
struct ReplaySoundCalls {
  bool fadeRamps = false;  // the phase turned to the fade out: 0x299418 on the ramps 2, 1 and 0
  bool endSound = false;   // the fade out's counter is at 10: 0x2A13A0, then 0x29A4E0
};

inline ReplaySoundCalls replaySoundCalls(std::int32_t phaseBefore, const ReplayPlayer& after) {
  return {.fadeRamps = phaseBefore == kReplayPlaying && after.phase == kReplayFadingOut,
          .endSound = phaseBefore == kReplayFadingOut && after.phase == kReplayFadingOut && after.fade == kReplayStopFade};
}

// 0x2A06B8: every request slot is freed and the queue emptied; the game's handle is stopped when it holds a voice (bit 0 of its word); the playing sound is none (id -1) and the idle count and wait word are 0xFFFF.
template <SoundTables Tables>
void clearSoundRequests(Tables& tables) {
  for (std::size_t slot = 0; slot < kRequestSlotCount; ++slot) tables.requestSlot(static_cast<std::int32_t>(slot)).inUse = 0;
  SoundGlobals& globals = tables.globals();
  globals.queueEnd = 0;
  globals.queueStart = 0;
  if ((tables.handle(tables.gameHandle()).word & kHandleHolds) != 0) stopHandleAt(tables, tables.gameHandle());
  globals.soundId = -1;
  globals.idleTicks = 0xFFFF;
  globals.waitWord = 0xFFFF;
}

// 0x29B580: for each listener and car, both sets' voices of the engine are stopped and its record reset (no set, nothing held, every part idle), with the car's surface voice (once a listener,
// as the game does); then the passing cars' pool is emptied. The game stops the whole set at +0x18 and then the whole set at +0x58; here part by part across both sets: each handle is its
// own, so the state is the same.
template <SoundTables Tables>
void releaseCarVoices(Tables& tables, std::array<std::array<EngineVoiceSlots, kEngineCars>, kEngineListeners>& engines, CarEffectState& effects) {
  for (auto& listener : engines) {
    for (std::size_t car = 0; car < kEngineCars; ++car) {
      EngineVoiceSlots& slots = listener[car];
      for (std::size_t part = 0; part < kEngineParts; ++part)
        for (auto& set : slots.handles) stopHandleAt(tables, set[part]);
      slots.set = -1;
      slots.held = {};
      stopHandleAt(tables, effects.cars[car].surface);
      slots.state = {};
    }
  }
  for (PassingVoice& voice : effects.passing) {
    stopHandleAt(tables, voice.handle);
    voice.car = -1;
  }
}

// The stop-all 0x2965D8: the flush runs once more (0x294000: what the tick asked of the voices so far is taken from their records, with the mixer's `report` of the tick as the flush at its
// start had it) and the commands it made are dropped (0x294C78); then the voices that are not locked are keyed off at once, and freed. Without the flush a voice keyed on earlier in the tick
// (the cars' sound runs before 0x2162A8) would be keyed on again by the next tick's flush.
template <SoundTables Tables, class PanTable, class Sink>
void stopAllVoices(Tables& tables, const SoundReport& report, PanTable panTable, Sink&& sink) {
  flushSound(tables, report, panTable, [](const SoundEvent&) {});   // 0x294000, its commands dropped (0x294C78)
  const SilencedVoices silenced = silenceUnlockedVoices(tables);
  for (std::int32_t core = 0; core < 2; ++core)
    for (std::int32_t i = 0; i < kVoicesPerHalf; ++i)
      if ((silenced.keyOffMasks[static_cast<std::size_t>(core)] >> i) & 1u) sink(SoundEvent{VoiceKey{core * kVoicesPerHalf + i, false}});
}

// The records the end of the race's sound writes beside the tables.
struct RaceSoundRecords {
  SoundCourse& course;
  std::array<std::array<EngineVoiceSlots, kEngineCars>, kEngineListeners>& engines;
  CarEffectState& effects;
};

// 0x29A4E0: the race's sound ends.
template <SoundTables Tables, class PanTable, class Sink>
void endRaceSound(Tables& tables, const RaceSoundRecords& records, const SoundReport& report, PanTable panTable, Sink&& sink) {
  records.course.soundMode = kSoundModeEnded;
  clearSoundRequests(tables);
  stopAllVoices(tables, report, panTable, sink);           // 0x29FE18: 0x2965D8,
  releaseCarVoices(tables, records.engines, records.effects);   // then 0x29B580
}

// 0x2162A8's calls on the sound. `report` is the mixer's of the tick (the stop-all's flush reads it).
template <SoundTables Tables, class PanTable, class Sink>
void applyReplaySound(Tables& tables, const RaceSoundRecords& records, const ReplaySoundCalls& calls, const SoundReport& report, PanTable panTable, Sink&& sink) {
  if (calls.fadeRamps)
    for (const std::int32_t ramp : {2, 1, 0}) fadeSoundRamp(tables, ramp, kReplayFadeOutRampFrames);
  if (calls.endSound) {
    stopMusicStream(tables, sink);
    endRaceSound(tables, records, report, panTable, sink);
  }
}

}  // namespace kamata::sim
