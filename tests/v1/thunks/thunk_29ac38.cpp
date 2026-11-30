#include "car_sound_globals.h"
#include "library_record.h"
#include "sim/engine_voice_stage.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarEngine (engine_voice_stage.h): a0 the car, a1 the set that sounds, a2 the revs, a3 the pitch word to move the pitch by, t0 the pan, t1 the listener; f12 the
// closeness, f13 the gain, f14 the fade. The car's sound record (0x1E36820 + 0x90 a car) gives the model and class bytes, the level (+4) and the speed (+0x40); the engine's
// number picks its bank (the short at 0x1D9A880 + 2 a number) and its volume in percent (the word at 0x1E365F0 + 4 a number). The voice start (0x2963F0) is called through the
// registry with the records stored, and they are read again after it.
void thunk_29ac38(Call& call) {
  constexpr std::uint32_t kVoiceStart = 0x2963F0u;
  const std::uint32_t car = call.argument(0), listener = call.argument(5), record = globals::kSoundRecords + car * globals::kSoundRecordBytes;
  const std::int32_t number = sim::engineNumber(globals::engineRows(call), static_cast<std::int32_t>(car), call.readU8(record + 1), call.readU8(record + 2));
  const std::uint32_t numberAt = static_cast<std::uint32_t>(number);
  const std::uint32_t bankIndex = static_cast<std::uint32_t>(static_cast<std::int16_t>(call.readU16(globals::kEngineBankOfNumber + 2 * numberAt)));
  const sim::EngineBank bank = globals::readEngineBank(call, globals::kEngineBanks + bankIndex * globals::kEngineBankBytes);
  sim::EngineCar engine;
  engine.speed = call.readFloat(record + 0x40);
  engine.level = call.readFloat(record + 4);
  engine.percent = call.readS32(globals::kEnginePercents + 4 * numberAt);
  engine.scaleOneScreen = globals::fromGp(call, 0x6E28);
  engine.scaleInMode = globals::fromGp(call, 0x6E24);
  engine.volumeCap = globals::fromGp(call, 0x6D28);
  const sim::EngineCall in{static_cast<std::int32_t>(car), static_cast<std::int32_t>(call.argument(1)), static_cast<std::int32_t>(call.argument(2)),
                           static_cast<std::int32_t>(call.argument(3)), static_cast<std::int32_t>(call.argument(4)), call.floatRegister(12), call.floatRegister(13), call.floatRegister(14)};
  const std::uint32_t at = globals::engineSlotsAt(car, listener);
  sim::EngineVoiceSlots slots = globals::readEngineSlots(call, at);
  const sim::EngineMix mix = globals::engineMix(call);
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const auto start = [&](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, sim::HandleRef handle) {
    tables.flush();
    random.flush();
    call.callWith(kVoiceStart, {static_cast<std::uint32_t>(group), static_cast<std::uint32_t>(pitch), static_cast<std::uint32_t>(volume), static_cast<std::uint32_t>(pan), 0, handle, 0});
    tables.reload();
    random.reset();
  };
  sim::soundCarEngine(tables, slots, bank, in, engine, mix, random, soundPanTable(call), start);
  random.flush();
  tables.flush();
  globals::writeEngineSlots(call, at, slots);
}

}  // namespace kamata::v1
