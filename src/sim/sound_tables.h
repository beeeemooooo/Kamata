#pragma once
// What the sound stages (the sound_*_stage.h headers) need of the state that holds the records: a way to
// reach each record by its number. A caller that holds all of it passes its arrays; the V1 thunks pass a view that reads each record from guest
// memory the first time it is asked for and stores the changes when the thunk is done or before it calls a function outside the stages (tests/v1/thunks/sound_map.h). The same number always gives the same
// object during a call, so that two references to one record see one copy.
//
// The request code also reaches the queue's slots by reference (`slotRef(n)` names slot n, `slotAt(ref)` is the slot a reference names: the same
// object as `requestSlot(n)`).
//
// Preconditions: a voice number is that of a voice the game names (a handle word names six bits, so up to 63; the allocator has 48); a ramp
// number is a byte; a channel is the number the game keeps; a group is the halfword a voice keeps; a request slot is below 8; `entry(id)` is for an
// id of the sound table (0x1F40 and up); a reverb is that of half 0 or 1 of the voices.
#include <concepts>
#include <cstdint>

#include "sim/sound_record.h"
#include "sim/sound_stream.h"

namespace kamata::sim {

template <class T>
concept SoundTables = requires(T& tables, std::int32_t n, HandleRef ref) {
  { tables.voice(n) } -> std::same_as<SoundVoice&>;
  { tables.stateWord(n) } -> std::same_as<VoiceStateWord&>;
  { tables.ramp(n) } -> std::same_as<SoundRamp&>;
  { tables.group(n) } -> std::same_as<const SoundGroup&>;
  { tables.streams() } -> std::same_as<StreamState&>;
  { tables.requestSlot(n) } -> std::same_as<RequestSlot&>;
  { tables.entry(n) } -> std::same_as<const SoundEntry&>;
  { tables.handle(ref) } -> std::same_as<SoundHandle&>;
  { tables.globals() } -> std::same_as<SoundGlobals&>;
  { tables.reverb(n) } -> std::same_as<SoundReverb&>;
  { tables.common() } -> std::same_as<SoundCommon&>;
  { tables.gameHandle() } -> std::same_as<HandleRef>;
  { tables.slotRef(n) } -> std::same_as<SlotRef>;
  { tables.slotAt(SlotRef{}) } -> std::same_as<RequestSlot&>;
};

}  // namespace kamata::sim
