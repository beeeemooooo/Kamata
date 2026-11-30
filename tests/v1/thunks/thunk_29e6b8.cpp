#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarMark (car_mark_voices.h): a0 the car. The original ends in a jump to an entry of 0x29DE90's body by the game's mode (one screen: 0x29E1D0, the split: 0x29E490; no
// other mode sounds a mark); the port makes the same choice over the records, as thunk_29de90 does for the entries. The voice start (0x2963F0) is called through the registry.
void thunk_29e6b8(Call& call) {
  const std::uint32_t car = call.argument(0);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::EffectCar record = globals::readEffectCar(call, car);
  const sim::EffectListener first = globals::readEffectListener(call, 0);
  sim::soundCarMark(tables, call.readS8(globals::kModeByteAddress), static_cast<std::int32_t>(car), record, first, call.readU8(globals::kWideByte) != 0, globals::oneScreenMarks(call),
                    globals::splitMarks(call), globals::volumeCap(call), random, globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
  globals::writeMark(call, car, record);
}

}  // namespace kamata::v1
