#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::stepFadingHandle (sound_master.h): a0 the address of a handle word (0: none).
void thunk_2a2238(Call& call) {
  GuestSoundTables tables(call);
  sim::stepFadingHandle(tables, call.argument(0), soundPanTable(call));
  tables.flush();
}

}  // namespace kamata::v1
