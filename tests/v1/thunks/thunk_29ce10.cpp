#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundNodeMarks (car_mark_voices.h): a0 the car. The voice start (0x2963F0) and the pad's request (0x203F78: the car, the kind 0, the level) are called through the registry.
void thunk_29ce10(Call& call) {
  const std::uint32_t car = call.argument(0);
  sim::CarEffectVoices voices = globals::readCarEffectVoices(call, car);
  const sim::NodeMarkSoundConstants k{globals::fromGp(call, 0x6DD4), globals::fromGp(call, 0x6DD0)};
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const auto askPad = [&call](std::int32_t player, std::int64_t kind, std::uint32_t level) {
    call.callWith(0x203F78u, {static_cast<std::uint32_t>(player), static_cast<std::uint32_t>(kind), level});
  };
  sim::soundNodeMarks(tables, voices, static_cast<std::int32_t>(car), globals::readEffectCar(call, car), k, globals::volumeCap(call), globals::ringNodes(call), globals::nodeWords(call), globals::voiceStart(call, tables, random), askPad);
  random.flush();
  tables.flush();
  globals::writeCarEffectVoices(call, car, voices);
}

}  // namespace kamata::v1
