#pragma once
// Starting a sound over the records: a new sound on the voice that was chosen (0x296078) and the choice of the voice with what happens to a
// handle when there is none (0x2963F0), and the two together as the game's requests make them (a voice for a sound id: the first half of
// 0x2A08E0 and 0x2A0A50). Reads and writes the fields of the records in the order the original does (stopping the caller's handle may release
// this very voice, which clears its update bits) and calls the kernels (sound_start.h). The C library's random state is a parameter, anything with
// `value()` that draws the next 31 bits (LibraryRandomStream; the V1 thunks read the state from the library's record only when a draw is made); what
// the driver is asked is given to `sink` as a SoundEvent (sound_event.h).
#include <cstdint>
#include <optional>

#include "sim/sound_record.h"
#include "sim/sound_start.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

namespace sound_start_detail {
// 0x296078, the handles: the one that held the voice lets go if it still names it; the caller's handle, if it holds a voice, is stopped and
// unlinked, then made to hold this one (and is the voice's owner); without a handle the voice has no owner.
template <SoundTables Tables>
void handOverVoice(Tables& tables, SoundVoice& voice, HandleRef handle, std::int32_t voiceNumber, std::int32_t group) {
  if (voice.owner != 0) {
    SoundHandle& previous = tables.handle(voice.owner);
    previous.word = releasedByNewSound(previous.word, voiceNumber);
  }
  if (handle == 0) {
    voice.owner = 0;
    return;
  }
  SoundHandle& caller = tables.handle(handle);
  if ((caller.word & kHandleHolds) != 0) {
    if (stopsVoice(caller.word)) stopHandleAt(tables, handle);
    unlinkHandleAt(tables, handle);
  }
  voice.owner = handle;
  caller.word = claimedHandle(caller.word, voiceNumber, group);
}
}  // namespace sound_start_detail

// 0x296078: the new sound `sound` (its `rampMutes` is read from the ramp here) on `sound.voice`, for the caller's `handle` (0: none). The voice
// is asked to have its reverb on or off by the group's kind (0x295FB8) and to start (its key: the next flush sends it).
template <SoundTables Tables, class Random, class PanTable>
void startVoiceOn(Tables& tables, NewSound sound, HandleRef handle, Random& random, PanTable panTable) {
  SoundVoice& voice = tables.voice(sound.voice);
  const SoundGroup& group = tables.group(sound.group);
  sound.rampMutes = tables.ramp(sound.ramp).mutes != 0;
  const StartedVoice started = startVoice(sound, group, [&]() { return random.value(); });
  voice.updateBits = started.updateBits;
  voice.pitch = started.pitch;
  voice.baseNote = started.baseNote;
  voice.sample = started.sample;
  voice.envelope = started.envelope;
  sound_start_detail::handOverVoice(tables, voice, handle, sound.voice, sound.group);
  voice.key = started.key;
  voice.flag = started.flag;
  voice.slot = started.slot;
  voice.pan = started.pan;
  voice.silentTicks = started.silentTicks;
  voice.group = static_cast<std::int16_t>(started.group);
  voice.panMode = started.panMode;
  voice.ramp = started.ramp;
  voice.targetVolume = started.targetVolume;
  voice.volume = started.volume;
  updateVoiceLevels(tables, sound.voice, panTable);
  askVoiceReverbAt(tables, sound.voice, group.startKind);
  tables.stateWord(sound.voice).word = kStatusOn;
}

// What 0x2963F0 does with the caller's handle when no voice can be had: nothing for no handle; a handle that holds nothing is left as it is
// (the result is its word shifted right once); a handle that holds a voice is stopped if it plays and unlinked.
struct HandleDrop {
  enum class Kind { NoHandle, HoldsNothing, Unlinked, NotHeld };
  Kind kind;
  std::uint32_t shiftedWord;  // for HoldsNothing
};

struct VoiceChoice {
  std::optional<std::int32_t> voice;  // the voice to start the sound on
  HandleDrop drop;                    // what happened to the handle when there is none
};

// 0x2963F0: a voice for sound group `group` and pan `pan`; with none, the caller's `handle` is let go of.
template <SoundTables Tables>
VoiceChoice chooseVoiceOrDrop(Tables& tables, std::int32_t group, std::int32_t pan, HandleRef handle) {
  if (const std::optional<std::int32_t> voice = pickVoiceFor(tables, group, pan)) return {voice, {HandleDrop::Kind::NoHandle, 0}};
  if (handle == 0) return {std::nullopt, {HandleDrop::Kind::NoHandle, 0}};
  const std::uint32_t word = tables.handle(handle).word;
  if ((word & kHandleHolds) == 0) return {std::nullopt, {HandleDrop::Kind::HoldsNothing, word >> 1}};
  if (stopsVoice(word)) stopHandleAt(tables, handle);
  const bool held = voiceHeldBy(tables, handle).has_value();
  unlinkHandleAt(tables, handle);
  return {std::nullopt, {held ? HandleDrop::Kind::Unlinked : HandleDrop::Kind::NotHeld, 0}};
}

// 0x2963F0: a sound of `group` for the caller's `handle` (0: none) with the given pitch (-1: the group's own), volume, pan, flag and ramp. A voice is chosen for the group and the pan; with
// none the handle's voice is stopped and unlinked (chooseVoiceOrDrop), with one the sound starts on it (0x296078, startVoiceOn). The caller's seven arguments are the original's.
template <SoundTables Tables, class Random, class PanTable>
void startSound(Tables& tables, std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp, Random& random,
                PanTable panTable) {
  const VoiceChoice choice = chooseVoiceOrDrop(tables, group, pan, handle);
  if (!choice.voice) return;
  NewSound sound{};
  sound.group = group;
  sound.givenPitch = pitch;
  sound.volume = static_cast<std::uint32_t>(volume);
  sound.pan = static_cast<std::uint32_t>(pan);
  sound.flag = static_cast<std::uint16_t>(flag);
  sound.voice = *choice.voice;
  sound.ramp = ramp;
  startVoiceOn(tables, sound, handle, random, panTable);
}

// The game's requests for a sound on a voice: the sound group is the sound id, no pitch is given, the pan is the middle and the flag 1, and the
// caller's handle is the game's. When the handle then holds a voice its given levels are set from the volume.
inline constexpr std::uint32_t kRequestPan = 0x40;
inline constexpr std::uint16_t kRequestFlag = 1;
inline constexpr std::uint32_t kRequestLevelShift = 2;

template <SoundTables Tables, class Random, class PanTable>
void startSoundOnVoice(Tables& tables, std::int32_t id, std::uint32_t volume, std::int32_t ramp, Random& random, PanTable panTable) {
  const HandleRef game = tables.gameHandle();
  const VoiceChoice choice = chooseVoiceOrDrop(tables, id, static_cast<std::int32_t>(kRequestPan), game);
  if (choice.voice) {
    NewSound sound{};
    sound.group = id;
    sound.givenPitch = kNoGivenPitch;
    sound.volume = volume;
    sound.pan = kRequestPan;
    sound.flag = kRequestFlag;
    sound.voice = *choice.voice;
    sound.ramp = ramp;
    startVoiceOn(tables, sound, game, random, panTable);
  }
  const std::uint32_t word = tables.handle(game).word;
  if ((word & kHandleHolds) == kHandleHolds)
    setVoicePair(tables, heldVoice(word), static_cast<std::uint16_t>(volume >> kRequestLevelShift), static_cast<std::uint16_t>(volume >> kRequestLevelShift),
                 panTable);
}

}  // namespace kamata::sim
