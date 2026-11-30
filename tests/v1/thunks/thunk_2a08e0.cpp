#include "library_record.h"
#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// A request to start sound a0 (a1 low half the volume, a2 the ramp), sim::requestSoundStart: a voice for the ids below the table; the first
// channel function (the entry's first two words) for the ids it chooses (a table id with nothing busy and the position out of the entry's range
// is one); nothing for the rest. The sound and the entry's third word are noted in the game (gp - 0x5A08, gp - 0x5A0C). The result in v0 is 1.
void thunk_2a08e0(Call& call) {
  constexpr std::uint32_t kLowHalf = 0xFFFF;
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  GuestSoundCourse course(call);
  sim::requestSoundStart(tables, course, static_cast<std::int32_t>(call.argument(0)), call.argument(1) & kLowHalf, static_cast<std::int32_t>(call.argument(2)),
                         random, soundPanTable(call), soundEventSink(call, tables, random));
  random.flush();
  tables.flush();
  call.setResult(1);
}

}  // namespace kamata::v1
