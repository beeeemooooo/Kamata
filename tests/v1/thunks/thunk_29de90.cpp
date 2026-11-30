#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// The generated function holds three of the original's: 0x29DE90, the first player's road noise (sim::soundRoadNoise: the car's record 0 and the handle at gp - 0x62E8), and its entries
// 0x29E1D0 (sim::soundCarMarkOneScreen, a0 the car) and 0x29E490 (sim::soundCarMarkSplit, a0 the car): the marks' sounds, which clear the mark byte of the car's record. The first
// listener's box limits the marks' gain; the byte at 0x1E36811 lets every car sound them. The voice start (0x2963F0) is called through the registry.
void thunk_29de90(Call& call) {
  const std::uint32_t entry = call.entry();
  if (entry != 0 && entry != 0x29DE90 && entry != 0x29E1D0 && entry != 0x29E490) {
    call.trap("an entry of 0x29DE90 that is not one of its three functions");
    return;
  }
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  if (entry == 0x29E1D0 || entry == 0x29E490) {
    const std::uint32_t car = call.argument(0);
    sim::EffectCar record = globals::readEffectCar(call, car);
    const sim::EffectListener first = globals::readEffectListener(call, 0);
    const bool wide = call.readU8(globals::kWideByte) != 0;
    if (entry == 0x29E1D0)
      sim::soundCarMarkOneScreen(tables, static_cast<std::int32_t>(car), record, first, wide, call.readS8(globals::kModeByteAddress) == 0, globals::oneScreenMarks(call), globals::volumeCap(call), random,
                                 globals::voiceStart(call, tables, random));
    else
      sim::soundCarMarkSplit(tables, record, first, wide, globals::splitMarks(call), globals::volumeCap(call), globals::voiceStart(call, tables, random));
    random.flush();
    tables.flush();
    globals::writeMark(call, car, record);
    return;
  }
  const sim::RoadNoiseConstants k{globals::fromGp(call, 0x6D68), globals::fromGp(call, 0x6D64), globals::fromGp(call, 0x6D60)};
  sim::soundRoadNoise(tables, call.globalPointer() - globals::kRoadHandleFromGp, globals::readEffectCar(call, 0), call.readS8(globals::kModeByteAddress) == 0, k, globals::volumeCap(call),
                 call.readS8(globals::kModeByteAddress) == 1, random, soundPanTable(call), globals::voiceStart(call, tables, random));
  random.flush();
  tables.flush();
}

}  // namespace kamata::v1
