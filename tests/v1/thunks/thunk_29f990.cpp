#include "car_loop_world.h"
#include "sim/car_sound_tick.h"
#include "sim/voice_services.h"

namespace kamata::v1 {

// sim::stepCarSound (car_sound_tick.h): the body of the main loop's sound call up to its call of the flush (0x294F08, the seam of the wiring). This thunk is not a drop-in replacement of 0x29F990 in a tree run: it leaves the flush call out (V0 gives the generated side a no-op symbol for it, v0_case_car_loops.cpp). The cars, listeners, effect voices and engines are read as values and the
// cars' sound is made through the registry (globals::LoopCalls); the voice start (0x2963F0) and the announcer's request (0x2A08E0) too. The master volume's fade is the byte and the two
// words at 0x1D9C680, the race's sound's flag the word at gp - 0x62AC, the focal length the camera's (0x1DE0CB0), the still vector 0x312280, the game's mode word 0x1DC0140.
void thunk_29f990(Call& call) {
  constexpr std::uint32_t kFade = 0x1D9C680, kFocal = 0x1DE0CB0, kStill = 0x312280, kGameMode = 0x1DC0140;
  const std::uint32_t gp = call.globalPointer();
  globals::CarSoundValues values;
  globals::readCarSoundValues(call, values);
  sim::CarSoundState state;
  state.reverb = {call.readU32(gp - 0x5620), call.readU32(gp - 0x561C)};
  state.fade = {call.readS8(kFade), call.readS32(kFade + 4), call.readS32(kFade + 8)};
  state.running = call.readS32(gp - 0x62AC);
  sim::CarSoundConstants k;
  k.nearestLimit = globals::fromGp(call, 0x6D34);
  k.bedSpeedFloor = globals::fromGp(call, 0x6D30);
  k.loweredScale = globals::fromGp(call, 0x6D2C);
  k.focalLength = call.readFloat(kFocal);
  k.stillVelocity = call.readVec4(kStill);
  k.gameMode = call.readS32(kGameMode);
  k.musicHeld = call.readS32(gp - 0x62D0) == 1;
  sim::CarSoundHandles handles;
  handles.beds = {gp - 0x5A38, gp - 0x5A34};
  handles.jingle = gp - 0x5A40;
  handles.fading = globals::fadingHandles(call);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  globals::LoopCalls calls(call, tables, values);
  sim::CarSoundWorld world{values.cars, values.listeners, values.effects, values.engines, {call.readS8(globals::kModeByteAddress), call.readU8(globals::kRequestsOffByte) != 0},
                           globals::coneConstants(call), globals::ringNodes(call)};
  const auto request = [&](std::int32_t id, std::uint32_t volume, std::int32_t ramp) {
    tables.flush();
    random.flush();
    call.callWith(0x2A08E0u, {static_cast<std::uint32_t>(id), volume, static_cast<std::uint32_t>(ramp)});
    tables.reload();
    random.reset();
  };
  sim::VoiceServices services{tables, random, soundPanTable(call), globals::voiceStart(call, tables, random)};
  sim::stepCarSound(services, calls, world, state, k, handles, globals::readLevelOptions(call), globals::nodeWords(call), request);
  random.flush();
  tables.flush();
  globals::writeCarSoundValues(call, values);
  call.writeU8(kFade, static_cast<std::uint8_t>(state.fade.direction));
  call.writeU32(kFade + 4, static_cast<std::uint32_t>(state.fade.count));
  call.writeU32(kFade + 8, static_cast<std::uint32_t>(state.fade.step));
  call.writeU32(gp - 0x62AC, static_cast<std::uint32_t>(state.running));
  call.writeU32(gp - 0x5620, state.reverb.first);
  call.writeU32(gp - 0x561C, state.reverb.second);
}

}  // namespace kamata::v1
