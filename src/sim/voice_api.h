#pragma once
// The game's voice API over the records, the layer between the cars' sound and the allocator (0x2968A8, 0x296A30, 0x296BF8, 0x296E00, 0x296E40, 0x296E78; 0x296DA0 is
// `setVoiceGivenVolume`, sound_voice_stage.h). A sound is kept by its handle: these set its pitch, volume or pan, move it to another handle or steal the voice of a
// quieter one. Each reads and writes the records' fields in the original's order (docs/behaviour/car-sound.md 2). The roles are assumed from the arithmetic.
#include <cstdint>
#include <optional>

#include "sim/sound_record.h"
#include "sim/sound_start_stage.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// 0x296E78: the base pitch of sound group `group`.
template <SoundTables Tables>
std::uint16_t groupBasePitch(Tables& tables, std::int32_t group) {
  return tables.group(group).basePitch;
}

// The bit the pitch setter raises in the update bits of a voice (the pitch word changed).
inline constexpr std::uint32_t kPitchUpdateBit = 0x20;

// 0x296E00: the volume of the voice a handle holds; nothing for a handle that holds none.
template <SoundTables Tables, class PanTable>
void setHandleVolume(Tables& tables, HandleRef handle, std::uint16_t volume, PanTable panTable) {
  if (const std::optional<std::int32_t> voice = voiceHeldBy(tables, handle)) setVoiceGivenVolume(tables, *voice, volume, panTable);
}

// 0x296BF8: the pitch of the voice a handle holds; the voice is marked used and the pitch is asked of the flush.
template <SoundTables Tables>
void setHandlePitch(Tables& tables, HandleRef handle, std::uint16_t pitch) {
  const std::optional<std::int32_t> voice = voiceHeldBy(tables, handle);
  if (!voice) return;
  SoundVoice& v = tables.voice(*voice);
  v.slot = kVoiceSlotUsed;
  v.pitch = pitch;
  v.updateBits |= kPitchUpdateBit;
}

// 0x296E40: the pitch, then the volume, of the voice a handle holds.
template <SoundTables Tables, class PanTable>
void setHandlePitchAndVolume(Tables& tables, HandleRef handle, std::uint16_t pitch, std::uint16_t volume, PanTable panTable) {
  setHandlePitch(tables, handle, pitch);
  setHandleVolume(tables, handle, volume, panTable);
}

// 0x2968A8: the voice that `from` holds (and plays) is handed to `to`, which lets go of the voice it held (stopping it if it played). Nothing changes for the same
// handle, no handle, or a `from` that does not hold and play a voice of its own.
template <SoundTables Tables>
void swapHandles(Tables& tables, HandleRef to, HandleRef from) {
  if (to == from || from == 0 || (tables.handle(from).word & (kHandleHolds | kHandlePlaying)) != (kHandleHolds | kHandlePlaying) || to == 0) return;
  const std::optional<std::int32_t> voice = voiceHeldBy(tables, from);
  if (!voice) return;
  const std::uint32_t word = tables.handle(to).word;
  if ((word & kHandleHolds) != 0 && tables.voice(heldVoice(word)).owner == to) {
    if ((word & kHandlePlaying) != 0) stopHandleAt(tables, to);
    unlinkHandleAt(tables, to);
  }
  tables.handle(to).word = tables.handle(from).word;
  tables.voice(*voice).owner = to;
  tables.handle(from).word &= ~(kHandleHolds | kHandlePlaying);
}

// 0x296A30: the pan of the voice a handle holds. A voice already on that side of the middle only has its pan set. Otherwise, in the two-player mode (`splitMode`, the
// signed byte of the game's mode word is 1) or when no other voice can take the sound over, the voice keeps its place and is given the mirrored pan (0xFF less it);
// else the sound moves to the voice the choice picks for the new pan: the old voice is released, and the sound starts again on the other with the same group, pitch,
// volume, flag and ramp (which draws from the generator when the group has a pitch spread).
template <SoundTables Tables, class Random, class PanTable>
void setHandlePan(Tables& tables, HandleRef handle, std::int32_t pan, bool splitMode, Random& random, PanTable panTable) {
  const std::optional<std::int32_t> held = voiceHeldBy(tables, handle);
  if (!held) return;
  SoundVoice& v = tables.voice(*held);
  const auto setLevels = [&](std::uint16_t value) {
    v.pan = value;
    updateVoiceLevels(tables, *held, panTable);
    v.slot = kVoiceSlotUsed;
  };
  if (samePanSide(v.pan, pan)) {
    setLevels(static_cast<std::uint16_t>(pan));
    return;
  }
  const auto mirrored = [&] { setLevels(static_cast<std::uint16_t>(0xFF - pan)); };
  if (splitMode) return mirrored();
  const std::optional<std::int32_t> other = pickVoiceFor(tables, v.group, pan);
  const HandleRef owner = v.owner;
  if (!other || v.key == kKeyOff || tables.stateWord(*held).word != kStatusOn || (owner != 0 && (tables.handle(owner).word & (kHandleHolds | kHandlePlaying)) != (kHandleHolds | kHandlePlaying)) ||
      *held == *other)
    return mirrored();
  v.owner = 0;
  if (owner != 0) tables.handle(owner).word &= ~(kHandleHolds | kHandlePlaying);
  NewSound sound{};
  sound.group = v.group;
  sound.givenPitch = v.pitch;
  sound.volume = v.targetVolume;
  sound.pan = static_cast<std::uint32_t>(pan);
  sound.flag = v.flag;
  sound.voice = *other;
  sound.ramp = v.ramp;
  releaseVoiceAt(tables, *held);
  startVoiceOn(tables, sound, owner, random, panTable);
}

}  // namespace kamata::sim
