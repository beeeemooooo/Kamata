#pragma once
// The game's requests for a sound over the records: asking a streamed channel to restart (0x2A13D0, 0x2A13F0), a request to start a sound
// (0x2A08E0) and a request that may start, wait in the queue or stop the sound that is playing (0x2A0A50). Reads and writes the fields of the
// records in the order the original does and calls the kernels (sound_request.h, sound_channel.h). What the driver or the channel functions are
// asked of the channel functions is given to `sink` as a ChannelCall, at the point where the original asks (the caller applies it then: a channel function may read what
// the stages have stored and write what they read, simstate.md 7.3).
#include <cstdint>
#include <optional>

#include "sim/sound_channel.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_record.h"
#include "sim/sound_request.h"
#include "sim/sound_start_stage.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// 0x2A13D0 and 0x2A13F0: the current channel is asked to restart with `id` and `value`, from the sound memory or from the game's.
template <SoundTables Tables>
ChannelRestart restartCurrentChannel(Tables& tables, ChannelRestart::Source source, std::uint32_t id, std::uint32_t value) {
  return restartRequest(source, static_cast<std::uint32_t>(tables.globals().currentChannel), id, value);
}

namespace sound_request_detail {
// The ramp a request that waited or was stopped for starts with.
inline constexpr std::int32_t kRampOfQueued = 1;

// 0x2A0A50: whether the sound entry of `id` asks to wait when busy (the group's priority byte below the table, the entry's third word above).
template <SoundTables Tables>
bool entryWaits(Tables& tables, std::int32_t id) {
  return entryWaitsWhenBusy(
      id, [&] { return groupPriorityAt(tables, id); }, [&] { return tables.entry(id).uncuttable; });
}

// 0x2A0A50: a request goes in slot `slot` and at the end of the queue of the game; it is the start too when the queue was empty. (The empty test
// elsewhere reads the queue's start, this appends at its end.)
template <SoundTables Tables>
void enqueueRequest(Tables& tables, std::int32_t slotNumber, std::int32_t id, std::uint32_t volume, std::uint32_t ramp) {
  SoundGlobals& globals = tables.globals();
  RequestSlot& slot = tables.requestSlot(slotNumber);
  const SlotRef self = tables.slotRef(slotNumber);
  const SlotRef end = globals.queueEnd;
  slot.inUse = 1;
  slot.id = id;
  slot.volume = volume;
  slot.ramp = ramp;
  slot.age = 0;
  slot.next = 0;
  if (end != 0) {
    slot.previous = end;
    globals.queueEnd = self;
    tables.slotAt(end).next = self;
  } else {
    globals.queueStart = self;
    slot.previous = 0;
    globals.queueEnd = self;
  }
}
}  // namespace sound_request_detail

// 0x2A08E0: a request to start sound `id` at `volume` on `ramp`. A sound below the table starts on a voice; 0x1F47 and 0x1F48 ask the first channel
// function; the other ids of the table ask it unless the course is busy or its position is in the entry's range. What is started is noted in the
// game's words (the sound and the wait word). `course` is what the request takes from the course and the front end, which are not the sound
// tables': `busy()` says whether the sound code takes the course to be busy (assumed role of two bytes), `positionInRange()` (asked only when it is
// not) whether the course position is in the range the table gives for the course direction.
template <SoundTables Tables, class Course, class Random, class PanTable, class Sink>
void requestSoundStart(Tables& tables, Course& course, std::int32_t id, std::uint32_t volume, std::int32_t ramp, Random& random, PanTable panTable,
                       Sink&& sink) {
  const SoundStartRoute route = startRouteOf(id);
  bool askFirstChannel = route == SoundStartRoute::AskFirstChannel;
  if (route == SoundStartRoute::CheckPosition) {
    const bool busy = course.busy();
    askFirstChannel = startsAfterCheck(busy, !busy && course.positionInRange());
  }
  if (route == SoundStartRoute::StartVoice) {
    startSoundOnVoice(tables, id, volume, ramp, random, panTable);
    tables.globals().waitWord = groupPriorityAt(tables, id);
    tables.globals().soundId = id;
  } else if (askFirstChannel) {
    const SoundEntry& entry = tables.entry(id);
    sink(ChannelCall{restartCurrentChannel(tables, ChannelRestart::Source::SoundMemory, entry.firstWord, entry.secondWord)});
    tables.globals().soundId = id;
    tables.globals().waitWord = tables.entry(id).uncuttable;
  }
}

// 0x2A0A50: a request for sound `id` at `volume` on `ramp`. Ids below 0x10E and from 0x13D to the table start a voice (without noting the sound);
// from 0x1F4F on they ask the second channel function (a clip from the game's memory); the others need a free request slot (none: false, the original's 0) and then start (0x2A08E0),
// wait in the queue, or stop the sound that is playing and start. True when done.
template <SoundTables Tables, class Course, class Random, class PanTable, class Sink>
bool requestSoundQueued(Tables& tables, Course& course, std::int32_t id, std::uint32_t volume, std::int32_t ramp, Random& random, PanTable panTable,
                        Sink&& sink) {
  switch (routeOfSoundId(id)) {
    case SoundRoute::StartVoice:
      startSoundOnVoice(tables, id, volume, ramp, random, panTable);
      return true;
    case SoundRoute::AskSecondChannel: {
      const SoundEntry& entry = tables.entry(id);
      sink(ChannelCall{restartCurrentChannel(tables, ChannelRestart::Source::GameMemory, entry.firstWord, entry.secondWord)});
      return true;
    }
    case SoundRoute::Queue:
      break;
  }
  const std::optional<std::int32_t> slot = firstFreeRequestSlotAt(tables);
  if (!slot) return false;
  SoundDispatchInputs in{};
  in.queueIsEmpty = tables.globals().queueStart == 0;
  in.currentRunning = in.queueIsEmpty && currentChannelRunning(tables);
  in.waitLimit = in.currentRunning ? soundWaitLimitAt(tables, id) : 0;
  in.idleTicks = tables.globals().idleTicks;
  in.currentWaits = tables.globals().waitWord != 0;
  const SoundDispatch dispatch = dispatchOfSound(in, [&] { return sound_request_detail::entryWaits(tables, id); });
  if (dispatch == SoundDispatch::Enqueue) {
    sound_request_detail::enqueueRequest(tables, *slot, id, volume, sound_request_detail::kRampOfQueued);
    return true;
  }
  if (dispatch == SoundDispatch::StopThenStart) {
    if (const std::optional<ChannelStop> stop = stopCurrentSound(tables)) sink(ChannelCall{*stop});
  }
  requestSoundStart(tables, course, id, volume, sound_request_detail::kRampOfQueued, random, panTable, sink);
  return true;
}

}  // namespace kamata::sim
