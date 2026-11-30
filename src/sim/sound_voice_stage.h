#pragma once
// The sound allocator's handles and voices over the records (sound_record.h, reached through a SoundTables): the group of a voice and its state
// (0x293F00, 0x295D00), the voice a handle holds and releasing, stopping and unlinking (0x296710, 0x296760, 0x2967D8, 0x296848), the choice of
// a voice for a new sound (0x295D60), the levels of a voice (0x294038) and the two setters of 0x296D30. Each reads and writes the fields of
// the records as the original does and calls the kernels (sound_voice.h, sound_voice_pick.h, sound_levels.h).
#include <cstdint>
#include <optional>

#include "sim/sound_levels.h"
#include "sim/sound_record.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice.h"
#include "sim/sound_voice_pick.h"

namespace kamata::sim {

// 0x293F00: the priority byte of sound group `group`.
template <SoundTables Tables>
std::uint8_t groupPriorityAt(Tables& tables, std::int32_t group) {
  return tables.group(group).priority;
}

// 0x295D00: voice `voice` is in sound group `group` and in use.
template <SoundTables Tables>
bool voiceInGroupAndUsedAt(Tables& tables, std::int32_t voice, std::int32_t group) {
  const SoundVoice& v = tables.voice(voice);
  return voiceInGroupAndUsed(v.group, group, tables.stateWord(voice).word, v.key);
}

// 0x296710: the voice the handle names holds, when the voice names the handle as its owner; none for no handle.
template <SoundTables Tables>
std::optional<std::int32_t> voiceHeldBy(Tables& tables, HandleRef handle) {
  if (handle == 0) return std::nullopt;
  return voiceOfHandle(handle, tables.handle(handle).word, [&](std::int32_t voice) { return tables.voice(voice).owner; });
}

// 0x296760: releasing voice `voice`; false (the original's 0) when it is locked and left alone.
template <SoundTables Tables>
bool releaseVoiceAt(Tables& tables, std::int32_t voice) {
  SoundVoice& v = tables.voice(voice);
  const VoiceRelease release = releaseVoice(v.locked != 0, v.owner != 0);
  if (!release.applied) return false;
  v.key = kKeyOff;
  v.updateBits = 0;
  if (release.clearsOwnerFlag) {
    SoundHandle& owner = tables.handle(v.owner);
    owner.word = withoutPlaying(owner.word);
  }
  return true;
}

// 0x2967D8: the voice of a handle that is playing is released; the result is the release's (false: none).
template <SoundTables Tables>
bool stopHandleAt(Tables& tables, HandleRef handle) {
  const std::optional<std::int32_t> voice = voiceHeldBy(tables, handle);
  return voice && stopsVoice(tables.handle(handle).word) && releaseVoiceAt(tables, *voice);
}

// 0x296848: a handle that holds a voice is unlinked from it, both ways; false when it held none.
template <SoundTables Tables>
bool unlinkHandleAt(Tables& tables, HandleRef handle) {
  const std::optional<std::int32_t> voice = voiceHeldBy(tables, handle);
  if (!voice) return false;
  SoundHandle& word = tables.handle(handle);
  word.word = unlinkedHandle(word.word);
  tables.voice(*voice).owner = 0;
  return true;
}

// 0x295FB8: the voice's reverb is asked on or off (sound_voice.h).
template <SoundTables Tables>
void askVoiceReverbAt(Tables& tables, std::int32_t voice, std::int32_t kind) {
  askVoiceReverb(tables.reverb(voiceHalf(voice)), voice, kind);
}

// 0x295D60: the voice to use for a new sound of group `group` and pan `pan`, none when no voice can serve.
template <SoundTables Tables>
std::optional<std::int32_t> pickVoiceFor(Tables& tables, std::int32_t group, std::int32_t pan) {
  const SoundGroup& g = tables.group(group);
  const auto candidateOf = [&](std::int32_t voice) {
    const SoundVoice& v = tables.voice(voice);
    VoiceCandidate c{};
    c.locked = v.locked != 0;
    c.tableState = tables.stateWord(voice).word;
    c.voiceState = v.key;
    c.inGroupAndUsed = voiceInGroupAndUsedAt(tables, voice, group);
    c.sameBank = samePanSide(pan, v.pan);
    c.free = !voiceInUse(v.slot);
    c.groupPriority = groupPriorityAt(tables, v.group);
    return c;
  };
  return pickVoice(g.kind, g.priority, candidateOf);
}

// 0x294038: the levels of voice `voice`, if it is in use, worked out from its pan or its given levels, its group's volume, its ramp and the
// game's stereo flag; the update bits for both levels are raised. `panTable(i)` reads the game's table of 128 pan weights.
template <SoundTables Tables, class PanTable>
void updateVoiceLevels(Tables& tables, std::int32_t voice, PanTable panTable) {
  SoundVoice& v = tables.voice(voice);
  if (!voiceInUse(v.slot)) return;
  VoiceLevelInputs in{};
  in.panMode = v.panMode;
  in.pan = v.pan;
  in.volume = v.volume;
  in.givenLeft = v.givenLeft;
  in.givenRight = v.givenRight;
  in.left = v.left;
  in.right = v.right;
  in.locked = v.locked != 0;
  in.groupVolume = in.locked ? 0 : tables.group(v.group).volume;
  in.rampLevel = tables.ramp(v.ramp).current;
  in.stereo = tables.globals().stereo != 0;
  const VoiceLevels levels = voiceLevels(in, panTable);
  v.left = levels.left;
  v.right = levels.right;
  v.updateBits |= kLevelsUpdateBits;
}

// 0x296D30, the first entry: for a voice in use, the pair of halfwords is stored, the pan mode becomes the given levels', the levels are worked
// out and the voice is marked used; false (nothing changes) when it is not in use.
template <SoundTables Tables, class PanTable>
bool setVoicePair(Tables& tables, std::int32_t voice, std::uint16_t first, std::uint16_t second, PanTable panTable) {
  SoundVoice& v = tables.voice(voice);
  if (!voiceInUse(v.slot)) return false;
  v.targetLeft = first;
  v.panMode = kPanGiven;
  v.targetRight = second;
  updateVoiceLevels(tables, voice, panTable);
  v.slot = kVoiceSlotUsed;
  return true;
}

// 0x296D30, the second entry (0x296DA0): for a voice in use, the given volume is stored, the levels are worked out and the voice is marked used.
template <SoundTables Tables, class PanTable>
bool setVoiceGivenVolume(Tables& tables, std::int32_t voice, std::uint16_t volume, PanTable panTable) {
  SoundVoice& v = tables.voice(voice);
  if (!voiceInUse(v.slot)) return false;
  v.targetVolume = volume;
  updateVoiceLevels(tables, voice, panTable);
  v.slot = kVoiceSlotUsed;
  return true;
}

}  // namespace kamata::sim
