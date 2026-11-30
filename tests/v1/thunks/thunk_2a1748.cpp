#include "car_sound_globals.h"
#include "sim/sound_hearing.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::hearSource (sound_hearing.h): f12 the listener's view, f13 the elevation's offset; a0 and a1 the listener's place and velocity, a2 and a3 the source's; t0 the
// pitch step's word, t1 the distance, t2 the pan, t3 the relative speed (a word of its own, or 0), then two words of the caller's stack: the view delta's and the elevation's
// (or 0). The result in v0 is whether the two are at one place on the ground. The pan and the pitch step are integer words, the others floats.
void thunk_2a1748(Call& call) {
  const sim::HearingEnd listener{call.readVec4(call.argument(0)), call.readVec4(call.argument(1))}, source{call.readVec4(call.argument(2)), call.readVec4(call.argument(3))};
  const std::uint32_t deltaAt = call.readU32(call.stackPointer()), elevationAt = call.readU32(call.stackPointer() + 8);
  const sim::Hearing h = sim::hearSource(listener, source, call.floatRegister(12), call.floatRegister(13), globals::hearingConstants(call), globals::pitchSteps(call));
  call.writeU32(call.argument(6), static_cast<std::uint32_t>(h.pan));
  if (deltaAt != 0) call.writeFloat(deltaAt, h.viewDelta);
  if (elevationAt != 0) call.writeFloat(elevationAt, h.elevation);
  call.writeFloat(call.argument(5), h.distance);
  if (call.argument(7) != 0) call.writeFloat(call.argument(7), h.relativeSpeed);
  call.writeU32(call.argument(4), static_cast<std::uint32_t>(h.pitchStep));
  call.setResult(h.coincident ? 1 : 0);
}

}  // namespace kamata::v1
