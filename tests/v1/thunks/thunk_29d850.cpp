#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarLanding (car_contact_voices.h): a0 the car, a1 the listener. The course's two tables are the pointers at gp - 0x591C (0x40 bytes a node: the place, the edge offsets)
// and gp - 0x5920 (0x28 bytes a node: the heading at +4). The original keeps the edge points on its own frame (0xE0 bytes below the caller's stack) and never writes their y and w:
// the port takes the words the frame holds. The voice start (0x2963F0) is called through the registry.
void thunk_29d850(Call& call) {
  constexpr std::uint32_t kNodesFromGp = 0x591C, kHeadingsFromGp = 0x5920, kFrameBytes = 0xE0, kStillVelocity = 0x1E36800, kListenerVelocity = 0x30, kFirstPoint = 0x10;
  const std::uint32_t car = call.argument(0), listenerNumber = call.argument(1);
  const sim::EffectCar record = globals::readEffectCar(call, car);
  const std::uint32_t nodeAt = call.readU32(call.globalPointer() - kNodesFromGp) + 0x40u * record.node;
  const std::uint32_t headingAt = call.readU32(call.globalPointer() - kHeadingsFromGp) + 0x28u * record.node;
  const sim::LandingNode node{call.readFloat(nodeAt), call.readFloat(nodeAt + 8), static_cast<std::int16_t>(call.readU16(nodeAt + 0x10)), static_cast<std::int16_t>(call.readU16(nodeAt + 0x14)),
                              static_cast<std::int16_t>(call.readU16(nodeAt + 0x38)), static_cast<std::int16_t>(call.readU16(nodeAt + 0x3C)), call.readFloat(headingAt + 4)};
  const std::uint32_t frame = call.stackPointer() - kFrameBytes;
  const sim::LandingStack stack{call.readVec4(frame + kFirstPoint), call.readVec4(frame)};
  const std::uint32_t listenerAt = globals::kListeners + listenerNumber * globals::kListenerBytes;
  const sim::HearingEnd listener{call.readVec4(listenerAt), call.readVec4(listenerAt + kListenerVelocity)};
  using globals::fromGp;
  sim::LandingConstants k;
  k.loudnessCeiling = fromGp(call, 0x6DB8);
  k.edgeScale = fromGp(call, 0x6DB4);
  k.halfTurn = fromGp(call, 0x6DB0);
  k.turn = fromGp(call, 0x6DAC);
  k.nodeBias = fromGp(call, 0x6DA8);
  k.foldWrap = fromGp(call, 0x6DA4);
  k.foldBase = fromGp(call, 0x6DA0);
  k.risingBase = fromGp(call, 0x6D9C);
  k.risingLimit = fromGp(call, 0x6D98);
  k.fallingBase = fromGp(call, 0x6D94);
  k.fallingLimit = fromGp(call, 0x6D90);
  k.risingTail = fromGp(call, 0x6D8C);
  k.fallingTail = fromGp(call, 0x6D88);
  k.rideAngle = fromGp(call, 0x6D84);
  k.first = {fromGp(call, 0x6D80), fromGp(call, 0x6D7C), fromGp(call, 0x6D78)};
  k.second = {fromGp(call, 0x6D74), fromGp(call, 0x6D70), fromGp(call, 0x6D6C)};
  const std::array<std::int32_t, sim::kPitchStepCount> steps = globals::pitchSteps(call);
  sim::CarEffectVoices voices = globals::readCarEffectVoices(call, car);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  sim::soundCarLanding(tables, voices, record, node, stack, listener, call.readFloat(listenerAt + 0x24), call.readVec4(kStillVelocity), k, fromGp(call, 0x6D28), globals::hearingConstants(call), std::span<const std::int32_t, sim::kPitchStepCount>(steps),
                       globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
  globals::writeCarEffectVoices(call, car, voices);
}

}  // namespace kamata::v1
