#pragma once
// The handles and voices of the game's sound allocator (0x296710, 0x296760, 0x296848, 0x2967D8, 0x295CC8, 0x295D00, 0x295FB8). These are
// the allocator's records, 48 of them. A handle is a word the caller keeps
// that says which voice it holds; a voice can be released and unlinked from its handle. The roles are assumed from the arithmetic. Pure
// functions of values (a handle is an opaque identifier, 0 for none: the thunks use its guest address); where the records live is in
// sim/sound_record.h and tests/v1/thunks/sound_map.h and docs/behaviour/fields-sound.md 1 and 2.
#include <cstdint>
#include <optional>

#include "sim/sound_record.h"

namespace kamata::sim {

// A handle word: bit 0 says it holds a voice, bit 1 that the voice is playing, bits 2 to 7 which voice, bits 8 to 19 the sound group
// (0x296078 sets it; assumed).
inline constexpr std::uint32_t kHandleHolds = 1u << 0;
inline constexpr std::uint32_t kHandlePlaying = 1u << 1;
inline constexpr std::uint32_t kHandleVoiceShift = 2;
inline constexpr std::uint32_t kHandleVoiceMask = 0x3F;
inline constexpr std::uint32_t kHandleGroupShift = 8;
inline constexpr std::uint32_t kHandleGroupMask = 0xFFF;

// The voice a handle word names (meaningful when it holds one).
inline std::int32_t heldVoice(std::uint32_t handleWord) { return static_cast<std::int32_t>((handleWord >> kHandleVoiceShift) & kHandleVoiceMask); }

// The allocator has 48 voices, 24 to each half.
inline constexpr std::int32_t kVoiceCount = 0x30;
inline constexpr std::int32_t kVoicesPerHalf = 0x18;

// A voice's slot word is -1 while the voice is not in use; the setters of 0x296D30 mark a voice in use with 1.
inline constexpr std::int32_t kVoiceSlotFree = -1;
inline constexpr std::int32_t kVoiceSlotUsed = 1;
inline bool voiceInUse(std::int32_t slotWord) { return slotWord != kVoiceSlotFree; }

// The key a voice is asked for (`SoundVoice::key`, consumed by the flush): a release asks for the key off, a new sound for the key on. Beside them, the words of the
// allocator's state table (`VoiceStateWord::word`): what the mixer said of a voice or what the flush last asked of it, bit 0 on and bit 1 ended. A voice whose word says
// ended counts as still in use until the mixer reports it (docs/behaviour/fields-sound.md 15).
inline constexpr std::int32_t kKeyOn = 1;
inline constexpr std::int32_t kKeyOff = 2;
inline constexpr std::int32_t kStatusOn = 1;
inline constexpr std::int32_t kStatusEnded = 2;

// 0x296710: the voice a handle holds, when the voice names the handle as its owner. `ownerOf(voice)` is the callable that gives the
// identifier of the owner a voice record keeps. None for no handle, a handle that holds nothing or one the voice does not name.
template <class OwnerOf>
std::optional<std::int32_t> voiceOfHandle(std::uint32_t handle, std::uint32_t handleWord, OwnerOf ownerOf) {
  if (handle == 0 || (handleWord & kHandleHolds) != kHandleHolds) return std::nullopt;
  const std::int32_t voice = heldVoice(handleWord);
  if (ownerOf(voice) != handle) return std::nullopt;
  return voice;
}

// 0x296760: releasing a voice. A voice that is locked is left alone; otherwise it goes to the ending state, its pending-update bits are cleared and the
// playing bit of the handle that owns it, if it has one, is cleared.
struct VoiceRelease {
  bool applied;           // the state and the pending-update bits are written
  bool clearsOwnerFlag;   // the owner's playing bit is cleared
};

inline VoiceRelease releaseVoice(bool locked, bool hasOwner) { return {!locked, !locked && hasOwner}; }

inline std::uint32_t withoutPlaying(std::uint32_t handleWord) { return handleWord & ~kHandlePlaying; }
// 0x296848: a handle that is unlinked from its voice holds nothing and plays nothing.
inline std::uint32_t unlinkedHandle(std::uint32_t handleWord) { return (handleWord & ~kHandleHolds) & ~kHandlePlaying; }
// 0x2967D8: stopping a handle releases its voice when the handle is playing.
inline bool stopsVoice(std::uint32_t handleWord) { return (handleWord & kHandlePlaying) != 0; }

// 0x295CC8: two pans (the halfword at +0x56 of a voice, or the value a new sound is chosen with) on the same side of 128.
inline constexpr std::int32_t kPanSplit = 0x80;
inline bool samePanSide(std::int32_t first, std::int32_t second) { return (first < kPanSplit) == (second < kPanSplit); }

// 0x295D00: a voice belongs to a group and is still in use: the group matches and a word of the voice's table or the voice's own state is
// the ending state.
inline bool voiceInGroupAndUsed(std::int32_t voiceGroup, std::int32_t group, std::int32_t tableState, std::int32_t voiceState) {
  return voiceGroup == group && (tableState == kStatusEnded || voiceState == kKeyOff);
}

// 0x295FB8: a voice's reverb is asked on (kind 1) or off (any other kind): its bit is added to the half's pending words, which the flush sends (and clears). Voices below 24 are
// in the first half; the bit counts from the half's first voice, and the shift is the original's 64-bit one (the count is taken modulo 64, the word keeps the low 32 bits).
inline constexpr std::int32_t kReverbOnKind = 1;
inline std::int32_t voiceHalf(std::int32_t voice) { return voice < kVoicesPerHalf ? 0 : 1; }
inline std::uint32_t reverbBit(std::int32_t voice) {
  const std::int32_t count = voice < kVoicesPerHalf ? voice : voice - kVoicesPerHalf;
  return static_cast<std::uint32_t>(std::uint64_t{1} << (static_cast<std::uint32_t>(count) & 63u));
}
inline void askVoiceReverb(SoundReverb& reverb, std::int32_t voice, std::int32_t kind) {
  (kind == kReverbOnKind ? reverb.voicesOn : reverb.voicesOff) |= reverbBit(voice);
}

}  // namespace kamata::sim
