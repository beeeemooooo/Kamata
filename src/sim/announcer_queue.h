#pragma once
// The announcer's queue of waiting requests, stepped once a tick by the main loop's sound call (0x2A0C90; docs/behaviour/car-sound.md 1, slice Q3d-1): how long the announcer has
// been idle, the request at the head started when the sound is free to be (or has waited long enough), and every waiting request aged and dropped when it has waited past its
// limit. The queue is a doubly linked list of the request slots (sound_record.h `RequestSlot`, `SoundGlobals::queueStart` and `queueEnd`). Each function is the body of one function of the
// original (its address in the comment). The roles are assumed from the arithmetic.
#include <cstdint>

#include "sim/sound_master.h"
#include "sim/sound_request_stage.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// 0x2A0768: a request slot is freed and taken out of the queue: its neighbours are linked to each other, and the queue's start and end follow.
template <SoundTables Tables>
void unlinkRequestSlot(Tables& tables, SlotRef ref) {
  RequestSlot& slot = tables.slotAt(ref);
  const SlotRef previous = slot.previous, next = slot.next;
  slot.inUse = 0;
  SoundGlobals& globals = tables.globals();
  if (previous == 0) {
    if (next == 0) {
      globals.queueEnd = 0;
      globals.queueStart = 0;
      return;
    }
    tables.slotAt(next).previous = 0;
    globals.queueStart = next;
    return;
  }
  if (next == 0) {
    tables.slotAt(previous).next = 0;
    globals.queueEnd = previous;
    return;
  }
  tables.slotAt(previous).next = next;
  tables.slotAt(next).previous = previous;
}

// The sound ids from which a request is a sound entry's (0x1F40) and the ticks the announcer's idle count stops at.
inline constexpr std::int32_t kFirstEntryId = 0x1F40;
inline constexpr std::int32_t kIdleTicksCeiling = 0xFFFF;

// Whether a request for sound `id` must not be cut in on the playing sound: a group of priority above 0, an entry whose `uncuttable` word is not 0.
template <SoundTables Tables>
bool requestUncuttable(Tables& tables, std::int32_t id) {
  return id < kFirstEntryId ? groupPriorityAt(tables, id) != 0 : tables.entry(id).uncuttable != 0;
}

// The ticks a waiting request for sound `id` may age before it is dropped (0x2A0C90's ageing): the halfword at +6 of a group's record, `SoundGroup::waitLimit`, or the word at +0xC of an
// entry's record, `SoundEntry::ageLimit` (D707). The head's own wait before it starts is `soundWaitLimitAt`'s (0x2A0A20: the word at +0x10, `SoundEntry::waitLimit`, 0 for a group).
template <SoundTables Tables>
std::int32_t requestAgeLimit(Tables& tables, std::int32_t id) {
  return id < kFirstEntryId ? static_cast<std::int32_t>(tables.group(id).waitLimit) : tables.entry(id).ageLimit;
}

// 0x2A0C90: the announcer's idle count (`SoundGlobals::idleTicks`, gp - 0x5A04) goes up while it is not busy (to 0xFFFF) and is cleared when it is. With a request at the head of the
// queue and the current channel running, the head starts (`request(id, volume, ramp)`: 0x2A08E0, the volume its low half) unless the idle count is below the sound's wait limit
// (`soundWaitLimitAt`) and the sound is uncuttable; it is then taken off the queue. Then every waiting request gets one tick older, and one that has aged past its limit
// (`requestAgeLimit`) is dropped when it is uncuttable.
template <SoundTables Tables, class Request>
void stepAnnouncerQueue(Tables& tables, Request request) {
  SoundGlobals& globals = tables.globals();
  if (announcerBusy(tables)) globals.idleTicks = 0;
  else if (globals.idleTicks < kIdleTicksCeiling) ++globals.idleTicks;
  if (globals.queueStart == 0) return;
  if (currentChannelRunning(tables)) {
    const RequestSlot& head = tables.slotAt(globals.queueStart);
    const bool waits = globals.idleTicks < soundWaitLimitAt(tables, head.id) && requestUncuttable(tables, head.id);
    if (!waits) {
      request(head.id, static_cast<std::uint16_t>(head.volume), static_cast<std::int32_t>(head.ramp));
      SoundGlobals& queue = tables.globals();
      RequestSlot& started = tables.slotAt(queue.queueStart);
      const SlotRef next = started.next;
      started.inUse = 0;
      queue.queueStart = next;
      if (next == 0) queue.queueEnd = 0;
      else tables.slotAt(next).previous = 0;
    }
  }
  for (SlotRef at = tables.globals().queueStart; at != 0;) {
    RequestSlot& slot = tables.slotAt(at);
    slot.age += 1;
    if (requestAgeLimit(tables, slot.id) < static_cast<std::int32_t>(slot.age) && requestUncuttable(tables, slot.id)) unlinkRequestSlot(tables, at);
    at = tables.slotAt(at).next;
  }
}

}  // namespace kamata::sim
