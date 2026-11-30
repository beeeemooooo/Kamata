#include "library_record.h"
#include "sim/voice_api.h"
#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::setHandlePan (voice_api.h): the pan a1 of the voice the handle a0 holds; the sound moves to another voice when that is chosen (and may draw from the
// library's generator). The game's mode word is the signed byte at 0x1E37440 (1: the two-player split).
void thunk_296a30(Call& call) {
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const bool splitMode = call.readS8(sound_memory::kBusySignedByte) == 1;
  sim::setHandlePan(tables, call.argument(0), static_cast<std::int32_t>(call.argument(1)), splitMode, random, soundPanTable(call));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
