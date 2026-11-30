#include "car_sound_globals.h"

namespace kamata::v1 {

// sim::engineLayerLevel (engine_voice_stage.h): a0 the layer's record less 8 bytes (the original's pointer: the width at +0x18, the low mark at +0x1A), a1 the car, a2 the
// set, a3 the listener; the held ticks of the set are the byte at +4 + set of the car's record for the listener. The level in v0.
void thunk_29a7c8(Call& call) {
  sim::EngineLayer layer;
  layer.width = static_cast<std::int16_t>(call.readU16(call.argument(0) + 0x18));
  layer.lowAt = static_cast<std::int16_t>(call.readU16(call.argument(0) + 0x1A));
  const std::uint32_t car = call.argument(1);
  const std::uint8_t held = call.readU8(globals::engineSlotsAt(car, call.argument(3)) + 4 + call.argument(2));
  call.setResult(sim::engineLayerLevel(layer, held, static_cast<std::int32_t>(car), globals::engineMix(call)));
}

}  // namespace kamata::v1
