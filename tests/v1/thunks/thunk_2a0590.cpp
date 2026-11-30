#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::followMusicLevel (sound_master.h): `SoundGlobals::musicHeld`, the game's word at gp - 0x62D0 (1: the music is left alone), the options' levels and the lowered level's scale at gp - 0x6D2C.
void thunk_2a0590(Call& call) {
  GuestSoundTables tables(call);
  sim::followMusicLevel(tables, globals::readLevelOptions(call), call.readS32(call.globalPointer() - 0x62D0) == 1, globals::fromGp(call, 0x6D2C));
  tables.flush();
}

}  // namespace kamata::v1
