#pragma once
// The sound allocator's records that the update tree writes, as one part of SimState (docs/behaviour/simstate.md 8.1): the 48 voices, a state
// word for each, the 8 ramps, the game's 8 request slots and the globals, the handle words, the three streamed slots and the course words the requests
// take. The table of sounds is read-only and belongs to `SimData` (`SoundData`, sim_data.h); the groups are the front end's, as the sound bank loads (`groups`).
#include <array>
#include <cstddef>

#include "sim/car_effect_state.h"
#include "sim/car_sound_handles.h"
#include "sim/car_sound_state.h"
#include "sim/engine_bank.h"
#include "sim/sound_channel.h"
#include "sim/sound_record.h"
#include "sim/sound_stream.h"
#include "sim/sound_voice.h"
#include "sim/start_countdown_sound.h"

namespace kamata::sim {

// The ramps of the sound levels: the flush steps 16 (0x294EA8: from 0x1D73AD0 to the groups at 0x1D73B70); the tree names the first 8.
inline constexpr std::size_t kSoundRampCount = 16;

// The sound groups the game has loaded (`kSoundGroupCount` records, sound_record.h), filled as the sound bank loads
// during a race (measured: 85 groups differ from the first call's by tick 5,134 of the owner's race, in every field), so the table is the front end's: `External`.

struct SoundState {
  std::array<SoundVoice, static_cast<std::size_t>(kVoiceCount)> voices;
  std::array<VoiceStateWord, static_cast<std::size_t>(kVoiceCount)> voiceStates;
  std::array<SoundRamp, kSoundRampCount> ramps;
  std::array<RequestSlot, kRequestSlotCount> requestSlots;
  SoundGlobals globals;
  std::array<SoundReverb, 2> reverbs;  // one for each half of the voices
  SoundCommon common;
  // The handle words (sound_record.h `HandleRef`): the handle of voice v is `handles[v]` (the word its owner names), the game's own is the last. `SoundCourse`
  // are the front end's: `External`; the tree reads the channel `globals.currentChannel` names.
  std::array<SoundHandle, static_cast<std::size_t>(kVoiceCount) + 1> handles;
  StreamState streams;  // the three streamed slots and what the callbacks keep (sound_stream.h)
  // What each car keeps of its engine sound for each listener (engine_bank.h): the table at 0x1D9A948 (the cars' sound, Q3; stepped by `soundCarEngine` from `stepCarSoundTick`).
  std::array<std::array<EngineVoiceSlots, kEngineCars>, kEngineListeners> engineVoices;
  // The tyre, wind, surface, collision and passing sounds' handles and timers (car_effect_state.h; stepped by the functions of the car voice headers from `stepCarSoundTick`).
  CarEffectState carEffects;
  // The main loop's sound call (car_sound_tick.h): its words, the sound's part of the 20 cars' records and the two listeners', and the handle words the cars' sound holds its voices by
  // (car_sound_handles.h: a handle of the engines and effects is a `HandleRef` into this table, from `car_handle::kFirst`).
  CarSoundState carSound;
  std::array<CarSoundRecord, kEngineCars> carRecords;
  std::array<SoundListener, 2> listeners;
  std::array<SoundHandle, car_handle::kCount> carHandles;
  StartCountdownSound startCountdown;  // the start countdown routine's count (start_countdown_sound.h)
  SoundCourse course;
  std::array<SoundGroup, kSoundGroupCount> groups;  // External
};

}  // namespace kamata::sim
