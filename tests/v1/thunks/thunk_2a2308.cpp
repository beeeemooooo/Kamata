#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stepFadingHandles (sound_master.h): the five handles at gp - 0x5A00 (8 bytes apart) are stepped in order.
void thunk_2a2308(Call& call) {
  GuestSoundTables tables(call);
  sim::stepFadingHandles(tables, globals::fadingHandles(call), soundPanTable(call));
  tables.flush();
}

}  // namespace kamata::v1
