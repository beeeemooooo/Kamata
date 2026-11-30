#include "sound_map.h"
#include "sim/announcer_queue.h"

namespace kamata::v1 {

// sim::unlinkRequestSlot (announcer_queue.h): a0 the address of a request slot of the queue.
void thunk_2a0768(Call& call) {
  GuestSoundTables tables(call);
  sim::unlinkRequestSlot(tables, call.argument(0));
  tables.flush();
}

}  // namespace kamata::v1
