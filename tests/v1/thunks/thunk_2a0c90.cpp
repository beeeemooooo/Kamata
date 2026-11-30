#include "sound_map.h"
#include "sim/announcer_queue.h"

namespace kamata::v1 {

// sim::stepAnnouncerQueue (announcer_queue.h): the announcer's idle count is the word at gp - 0x5A04 (`SoundGlobals::idleTicks`). The request to start (0x2A08E0) is called through the registry with the records stored and read again after; a request's wait limit (a group's: 0x293F20, the halfword at +6 of its record;
// a sound entry's: the word at +0xC of its record) is read through the tables, which are the memory.
void thunk_2a0c90(Call& call) {
  GuestSoundTables tables(call);
  const auto request = [&](std::int32_t id, std::uint32_t volume, std::int32_t ramp) {
    tables.flush();
    call.callWith(0x2A08E0u, {static_cast<std::uint32_t>(id), volume, static_cast<std::uint32_t>(ramp)});
    tables.reload();
  };
  sim::stepAnnouncerQueue(tables, request);
  tables.flush();
}

}  // namespace kamata::v1
