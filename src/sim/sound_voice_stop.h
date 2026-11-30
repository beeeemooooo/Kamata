#pragma once
// The stop-all of the voices (K4 Q4b, docs/behaviour/streams.md 9): `0x2965D8`, which a mode's start runs before it opens its streams. Every voice that is not locked is freed (its slot word
// -1, the handle that held it no longer plays or holds it, the voice's state word zeroed) and asked to be keyed off directly, the voices of each core as a mask of the core (voice
// `core * 24 + i` is bit `i`). The flush `0x294000` it runs first and the dropping of the commands that flush made (`0x294C78`) are the caller's: the batch after it is empty (D669, D684).
//
// Two uses, which is why the state change and the masks are apart. A run that is set up (`openStreams`, sound_stream_init.h) has just had its state reset: no voice has been keyed on, so
// the key-offs the original asks have nothing to stop and make no event, and only the state change is wanted (the masks are all ones there: every voice is unlocked; they are not zero).
// A check against the game's own stop-all (V0, V4) wants the masks as well.
#include <array>
#include <cstdint>

#include "sim/sound_record.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice.h"

namespace kamata::sim {

// What the game keys off directly in a stop-all: the voices of each core that are not locked.
struct SilencedVoices {
  std::array<std::uint32_t, 2> keyOffMasks;
};

// The masks of the voices a stop-all keys off, from the state as it is.
template <SoundTables Tables>
[[nodiscard]] SilencedVoices unlockedVoiceMasks(Tables& tables) {
  SilencedVoices result{};
  for (std::int32_t core = 0; core < 2; ++core)
    for (std::int32_t i = 0; i < kVoicesPerHalf; ++i)
      if (tables.voice(core * kVoicesPerHalf + i).locked == 0) result.keyOffMasks[static_cast<std::size_t>(core)] |= 1u << i;
  return result;
}

// The state change of a stop-all: every voice that is not locked is freed and its handle no longer holds or plays it; the state words are zeroed.
template <SoundTables Tables>
void freeUnlockedVoices(Tables& tables) {
  for (std::int32_t core = 0; core < 2; ++core) {
    for (std::int32_t i = 0; i < kVoicesPerHalf; ++i) {
      SoundVoice& v = tables.voice(core * kVoicesPerHalf + i);
      if (v.locked != 0) continue;
      v.slot = kVoiceSlotFree;
      if (v.owner != 0) {
        SoundHandle& owner = tables.handle(v.owner);
        owner.word &= ~(kHandleHolds | kHandlePlaying);
        v.owner = 0;
      }
    }
  }
  for (std::int32_t voice = 0; voice < kVoiceCount; ++voice) tables.stateWord(voice) = VoiceStateWord{};
}

// The whole stop-all as the game runs it: the masks (taken before the voices are freed, from the voices that were not locked) and the state change.
template <SoundTables Tables>
[[nodiscard]] SilencedVoices silenceUnlockedVoices(Tables& tables) {
  const SilencedVoices masks = unlockedVoiceMasks(tables);
  freeUnlockedVoices(tables);
  return masks;
}

}  // namespace kamata::sim
