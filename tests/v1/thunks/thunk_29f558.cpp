#include "library_record.h"
#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundJingle (race_sound_beds.h): the selector is the byte at 0x1E373BA (the first listener's record +0x4A), the jingle's handle the word at gp - 0x5A40.
void thunk_29f558(Call& call) {
  constexpr std::uint32_t kSelector = 0x1E373BA;
  std::uint8_t selector = call.readU8(kSelector);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundJingle(tables, selector, call.globalPointer() - 0x5A40, globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
  call.writeU8(kSelector, selector);
}

}  // namespace kamata::v1
