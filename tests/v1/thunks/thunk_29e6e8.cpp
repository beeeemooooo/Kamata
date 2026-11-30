#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundRain (race_ambience_voices.h): a0 the player. The two rain voices are the handle words at gp - 0x5A30 and gp - 0x5A2C.
void thunk_29e6e8(Call& call) {
  const std::uint32_t player = call.argument(0);
  const std::uint32_t handles = call.globalPointer() - globals::kRainHandlesFromGp;
  const sim::RainConstants k{globals::fromGp(call, 0x6D3C), globals::fromGp(call, 0x6D38)};
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  // The record is read for a player of the first two; the original reads it only for those.
  const sim::EffectCar record = static_cast<std::int32_t>(player) < 2 ? globals::readEffectCar(call, player) : sim::EffectCar{};
  sim::soundRain(tables, {handles, handles + 4}, static_cast<std::int32_t>(player), call.readS8(globals::kModeByteAddress) == 0, record, k, soundPanTable(call),
                 globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
