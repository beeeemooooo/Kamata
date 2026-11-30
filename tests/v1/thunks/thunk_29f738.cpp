#include "library_record.h"
#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundBeds (race_sound_beds.h): the beds' handles are the words at gp - 0x5A38 and gp - 0x5A34; the speed of the first car is its record's +0x40, the floor the word at gp - 0x6D30.
void thunk_29f738(Call& call) {
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const std::array<sim::HandleRef, 2> beds{call.globalPointer() - 0x5A38, call.globalPointer() - 0x5A34};
  sim::soundBeds(tables, call.readS8(globals::kModeByteAddress), call.readU8(globals::kRequestsOffByte) != 0, call.readFloat(globals::kSoundRecords + 0x40),
                 globals::fromGp(call, 0x6D30), beds, globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
