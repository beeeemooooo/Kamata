#include "library_record.h"
#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// A request for sound a0 (a1 low half the volume, a2 the ramp), sim::requestSoundQueued: ids by sim::routeOfSoundId. A voice at once (without
// noting the sound); the second channel function (the entry's first two words); or the queue: with a free request slot (none: result 0) the
// request starts (0x2A08E0), waits in the slot, or stops the playing sound and starts (sim::dispatchOfSound). From the slot on, the ramp is 1
// where the caller's a2 was. The result in v0 is 1 when done.
void thunk_2a0a50(Call& call) {
  constexpr std::uint32_t kLowHalf = 0xFFFF;
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  GuestSoundCourse course(call);
  const bool done = sim::requestSoundQueued(tables, course, static_cast<std::int32_t>(call.argument(0)), call.argument(1) & kLowHalf,
                                            static_cast<std::int32_t>(call.argument(2)), random, soundPanTable(call),
                                            soundEventSink(call, tables, random));
  random.flush();
  tables.flush();
  call.setResult(done ? 1 : 0);
}

}  // namespace kamata::v1
