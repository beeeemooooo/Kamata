#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarTyre (car_body_voices.h): a0 the listener (and the player's record of the same number). The course node's word is the entry of the table the global
// pointer's -0x5614 points at, by the listener's node.
void thunk_29cb88(Call& call) {
  const std::uint32_t n = call.argument(0);
  const sim::EffectCar record = globals::readEffectCar(call, n);
  const sim::EffectListener view = globals::readEffectListener(call, n);
  const std::uint32_t nodeWord = call.readU32(call.readU32(call.globalPointer() - globals::kNodeBitsFromGp) + 4u * view.node);
  const sim::TyreConstants k{globals::fromGp(call, 0x6DE4), globals::fromGp(call, 0x6DE0), globals::fromGp(call, 0x6DDC), globals::fromGp(call, 0x6DD8)};
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundCarTyre(tables, globals::readCarEffectVoices(call, n), record.speed, view.speed, nodeWord, k, call.readS8(globals::kModeByteAddress) == 1, random, soundPanTable(call),
                    globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
