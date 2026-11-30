#include "car_sound_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::engineLayerStarts (engine_voice_stage.h): a0 the layer's record less 8 bytes (the start chance at +0x16, the low mark at +0x1A, the high mark at +0x1C), a1 the car, a2
// the set, a3 the part, t0 the listener. The part's state byte is written when the draw is made; the draw is the library's. The answer in v0.
void thunk_29a8d8(Call& call) {
  const std::uint32_t at = globals::engineSlotsAt(call.argument(1), call.argument(4));
  sim::EngineLayer layer;
  layer.startChance = static_cast<std::int16_t>(call.readU16(call.argument(0) + 0x16));
  layer.lowAt = static_cast<std::int16_t>(call.readU16(call.argument(0) + 0x1A));
  layer.highAt = static_cast<std::int16_t>(call.readU16(call.argument(0) + 0x1C));
  const std::int32_t set = static_cast<std::int32_t>(call.argument(2)), part = static_cast<std::int32_t>(call.argument(3));
  sim::EngineVoiceSlots slots;
  for (std::uint32_t s = 0; s < sim::kEngineSets; ++s) slots.held[s] = call.readU8(at + 4 + s);
  slots.state[static_cast<std::size_t>(part)] = call.readU8(at + 6 + static_cast<std::uint32_t>(part));
  AliasGuard guard(call);
  library_record::LazyRandom random(call, guard);
  const bool starts = sim::engineLayerStarts(layer, slots, set, part, random);
  random.flush();
  call.writeU8(at + 6 + static_cast<std::uint32_t>(part), slots.state[static_cast<std::size_t>(part)]);
  call.setResult(starts ? 1 : 0);
}

}  // namespace kamata::v1
