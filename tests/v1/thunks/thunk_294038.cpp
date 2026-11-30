#include "sound_map.h"

namespace kamata::v1 {

// The levels of voice a0 (sim::updateVoiceLevels): nothing for a voice that is not in use. The pan table is the game's, read as it is asked.
void thunk_294038(Call& call) {
  GuestSoundTables tables(call);
  sim::updateVoiceLevels(tables, static_cast<std::int32_t>(call.argument(0)), soundPanTable(call));
  tables.flush();
}

}  // namespace kamata::v1
