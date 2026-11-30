#pragma once
// What the game does to its streamed slots at a mode switch (K4 Q4b, docs/behaviour/streams.md 9): the set-up of the streams `0x2A0E48` and what it calls (the stop-all of the voices
// `0x2965D8`, which runs before it, is sound_voice_stop.h). The set-up closes every slot (`0x298F28`, which calls `0x298E40`), opens three (`0x297CC0`, which looks for a free record with `0x297C38`; the music's left and
// right with the ramp 2 and no level, the announcer's with the ramp 1 and the full level) and wakes them (`0x298B40`). What the program does not carry is the driver's side: the
// driver's record of each slot, the commands it is sent (the three voices' attributes, the key, the `0x0202` command 4 that asks it to prepare them: the mixer answers it with the
// slots' prepared callback, which the program takes as input, D666), the wait for the driver to stop a slot that is still playing (`0x298C38` with its status polls and `0x298EB0`)
// and the flush `0x294000` it runs first. A set-up of streams that still has a slot playing is refused: a mode switch in this program starts from a run that has none.
//
// Everything here is the game's, ported by meaning. What the loader of the sound gives and no recording does (the token, the buffers, the options' levels) is ours: sound_stream_init.h.
#include <cstddef>
#include <cstdint>

#include "sim/sim_fault.h"
#include "sim/sound_levels.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_data.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// The arguments of the set-up's three `0x297CC0` calls and the search's result for no free record.
inline constexpr std::int32_t kFullStreamLevel = 0x3FFF;
inline constexpr std::int32_t kAnnouncerRamp = 1, kMusicOpenRamp = 2;
inline constexpr std::int32_t kNoSlot = -1;

// 0x297C38: the first record that is not in use, `kNoSlot` when the three are.
inline std::int32_t freeStreamSlot(const StreamState& streams) {
  for (std::size_t slot = 0; slot < kStreamSlotCount; ++slot)
    if (streams.slots[slot].open == 0) return static_cast<std::int32_t>(slot);
  return kNoSlot;
}

// 0x298E40: every slot is closed (its voice released first if it was in use) and left in the closed state the callbacks and the wake-up look for.
template <SoundTables Tables>
void closeStreams(Tables& tables) {
  for (std::size_t slot = 0; slot < kStreamSlotCount; ++slot) {
    StreamSlot& s = tables.streams().slots[slot];
    if (s.open != 0) {
      SoundVoice& v = tables.voice(kStreamFirstVoice - static_cast<std::int32_t>(slot));  // 0x2967B0: the key off and the changed fields forgotten
      v.key = kKeyOff;
      v.updateBits = 0;
    }
    s.open = 0;
    s.state = kStreamClosed;
  }
}

// 0x298F28's test: no slot is open in a state other than closed.
inline bool everyStreamIdle(const StreamState& streams) {
  for (const StreamSlot& s : streams.slots)
    if (s.open != 0 && s.state != kStreamClosed) return false;
  return true;
}

// 0x297CC0: the first free record is opened and its voice made ready (locked, given levels, no key); the slot's number, `kNoSlot` when none was free. The record keeps what is not named
// here (its state byte, its buffer, the driver's fields). The voice's reverb is asked off by the wake-up, not here.
template <SoundTables Tables>
std::int32_t openStreamSlot(Tables& tables, std::int32_t left, std::int32_t right, std::int32_t ramp) {
  StreamState& streams = tables.streams();
  const std::int32_t slot = freeStreamSlot(streams);
  if (slot == kNoSlot) return kNoSlot;
  const std::int32_t voiceNumber = kStreamFirstVoice - slot;
  SoundVoice& v = tables.voice(voiceNumber);
  if (v.owner != 0) throw SimFault("stream: a stream voice held by a handle");  // 0x296848 unlinks it; no sound takes a locked voice; checked before the record is written
  StreamSlot& s = streams.slots[static_cast<std::size_t>(slot)];
  s.base = tables.globals().channelToken;
  s.disc = 0;
  s.half = 0;
  s.position = 0;
  s.changed = 0;
  s.length = 1;
  s.repeat = 1;
  s.memoryClip = 0;
  s.stride = kSilencePageStride;
  s.open = 1;
  v.panMode = kPanGiven;
  v.key = 0;
  v.flag = 0;
  v.slot = 0;
  v.locked = 1;
  v.ramp = static_cast<std::uint8_t>(ramp);
  v.targetLeft = static_cast<std::uint16_t>(left);
  v.targetRight = static_cast<std::uint16_t>(right);
  const bool muted = tables.ramp(ramp).mutes != 0;
  v.givenLeft = muted ? 0 : static_cast<std::uint16_t>(left);
  v.givenRight = muted ? 0 : static_cast<std::uint16_t>(right);
  v.left = static_cast<std::int16_t>(left);
  v.right = static_cast<std::int16_t>(right);
  v.updateBits = 0;
  streams.sent[static_cast<std::size_t>(slot)] = s.base;  // the driver's record of the slot, which 0x297CC0 fills with the token
  return slot;
}

// 0x298B40: the slots in `mask` that are open and in the closed state are woken: the position 1, the state 0, the voice's reverb asked off.
template <SoundTables Tables>
void wakeStreamSlots(Tables& tables, std::uint32_t mask) {
  for (std::size_t slot = 0; slot < kStreamSlotCount; ++slot) {
    StreamSlot& s = tables.streams().slots[slot];
    if (s.open == 0 || s.state != kStreamClosed || ((mask >> slot) & 1u) == 0) continue;
    s.position = 1;
    s.state = 0;
    askVoiceReverbAt(tables, kStreamFirstVoice - static_cast<std::int32_t>(slot), 0);
  }
}

// 0x2A0E48 for a run whose slots are idle: close, open the music's pair and the announcer's slot, wake the three. False (the original's 0) when a record could not be opened, which
// leaves the ones before it open. A slot still playing is refused (see the head of this file).
template <SoundTables Tables>
[[nodiscard]] bool reopenStreams(Tables& tables) {
  if (!everyStreamIdle(tables.streams())) throw SimFault("stream: the streams' set-up with a slot still playing (the driver's stop is not carried)");
  closeStreams(tables);
  const std::int32_t first = openStreamSlot(tables, 0, 0, kMusicOpenRamp);
  const std::int32_t second = openStreamSlot(tables, 0, 0, kMusicOpenRamp);
  const std::int32_t third = openStreamSlot(tables, kFullStreamLevel, kFullStreamLevel, kAnnouncerRamp);
  if (first == kNoSlot || second == kNoSlot || third == kNoSlot) return false;
  wakeStreamSlots(tables, (1u << first) | (1u << second) | (1u << third));
  return true;
}

}  // namespace kamata::sim
