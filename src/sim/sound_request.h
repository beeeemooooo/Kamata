#pragma once
// What the game does with a request for a sound (0x2A08E0 starts it, 0x2A0A50 starts it, queues it or turns it into a request to a channel
// function): which way a sound id goes, when a request waits in the queue of the game, and the links of that queue. The roles are assumed
// from the arithmetic. Pure functions of values; the records are in sim/sound_record.h, their field maps in tests/v1/thunks/sound_map.h and docs/behaviour/fields-sound.md 10.
#include <cstdint>

#include "sim/sound_channel.h"

namespace kamata::sim {

// 0x2A0A50: how a sound id is handled. Ids below 0x10E and from 0x13D to the table's start (0x1F40) start a voice at once; the ids of the table
// from 0x1F4F on ask the second channel function; the others (0x10E to 0x13C and 0x1F40 to 0x1F4E) go through the queue.
inline constexpr std::int32_t kStartedAtOnceBelow = 0x10E;
inline constexpr std::int32_t kStartedAtOnceFrom = 0x13D;  // up to the table's start
inline constexpr std::int32_t kSecondChannelFunctionFrom = 0x1F4F;

enum class SoundRoute { StartVoice, AskSecondChannel, Queue };

inline SoundRoute routeOfSoundId(std::int32_t id) {
  if (id < kStartedAtOnceBelow || (id >= kStartedAtOnceFrom && id < kSoundTableFirstId)) return SoundRoute::StartVoice;
  if (id >= kSecondChannelFunctionFrom) return SoundRoute::AskSecondChannel;
  return SoundRoute::Queue;
}

// 0x2A0A50: what a queued sound does when a slot is free. A request starts at once, waits in the queue, or stops the sound that is playing
// and then starts. `entryWaits` is the callable that tells whether the entry asks to wait (the original asks only where it needs the answer).
struct SoundDispatchInputs {
  bool queueIsEmpty;
  bool currentRunning;       // the current channel runs (only meaningful when the queue is empty)
  std::int32_t waitLimit;    // the sound entry's wait limit (0x2A0A20), read when the queue is empty and the channel runs
  std::int32_t idleTicks;    // the announcer's idle count
  bool currentWaits;         // the playing sound's wait word is set (assumed role: it is the word the entries' wait test reads)
};

enum class SoundDispatch { Start, Enqueue, StopThenStart };

template <class EntryWaits>
SoundDispatch dispatchOfSound(const SoundDispatchInputs& in, EntryWaits entryWaits) {
  if (in.queueIsEmpty && in.currentRunning) {
    if (in.idleTicks < in.waitLimit) return entryWaits() ? SoundDispatch::Enqueue : SoundDispatch::Start;
    return SoundDispatch::Start;
  }
  if (entryWaits()) return SoundDispatch::Enqueue;
  return in.currentWaits ? SoundDispatch::StopThenStart : SoundDispatch::Enqueue;
}

// A sound entry waits when busy if its wait word is not zero: the group's priority byte for an id below the table, the entry's third word from
// the table on. `priority()` and `entryWord()` read them (assumed roles).
template <class Priority, class EntryWord>
bool entryWaitsWhenBusy(std::int32_t id, Priority priority, EntryWord entryWord) {
  return (id < kSoundTableFirstId ? static_cast<std::uint32_t>(priority()) : static_cast<std::uint32_t>(entryWord())) != 0;
}

// 0x2A08E0: how a request to start a sound is carried out. The ids below the table start a voice; 0x1F47 and 0x1F48 ask the first channel
// function; the other table ids ask it unless a busy byte is set or the course position is in the entry's range (`CheckPosition`: the caller
// reads the two and calls startsAfterCheck).
inline constexpr std::int32_t kAlwaysAskFirstChannelFrom = 0x1F47;
inline constexpr std::int32_t kAlwaysAskFirstChannelEnd = 0x1F49;

enum class SoundStartRoute { StartVoice, AskFirstChannel, CheckPosition };

inline SoundStartRoute startRouteOf(std::int32_t id) {
  if (id < kSoundTableFirstId) return SoundStartRoute::StartVoice;
  if (id >= kAlwaysAskFirstChannelFrom && id < kAlwaysAskFirstChannelEnd) return SoundStartRoute::AskFirstChannel;
  return SoundStartRoute::CheckPosition;
}

// After the check: the first channel function is asked when nothing is busy and the position is outside the range.
inline bool startsAfterCheck(bool busy, bool positionInRange) { return !busy && !positionInRange; }

}  // namespace kamata::sim
