#include "library_record.h"
#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::modulateBeds (race_sound_beds.h): the wind of the beds (the handles at gp - 0x5A38 and gp - 0x5A34), three draws of the generator.
void thunk_29f868(Call& call) {
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const std::array<sim::HandleRef, 2> beds{call.globalPointer() - 0x5A38, call.globalPointer() - 0x5A34};
  sim::modulateBeds(tables, beds, call.readS8(sound_memory::kBusySignedByte) == 1, random, soundPanTable(call));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
