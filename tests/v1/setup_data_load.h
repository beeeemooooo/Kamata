#pragma once
// The part of `SimData` and the `RaceConfig` that the set-up reads (docs/behaviour/setup-and-seed.md 5, 6 and 9.5), made from the oracle's snapshot through a
// `Call` over the machine, as sim_data_load.h makes the rest. The loader of K2 replaces all of this with a read of the disc and of the menu's result; until
// then it is a test tool, the only code that knows where each of these words lives (simstate.md 1.4).
#include <cstddef>
#include <cstdint>

#include "record_io.h"
#include "sim/race_config.h"
#include "sim/race_mode_rules.h"
#include "sim/sim_data.h"
#include "thunk.h"
#include "thunks/car_model_map.h"
#include "thunks/course_globals.h"
#include "thunks/particle_env.h"
#include "thunks/random_record.h"
#include "thunks/spec_layout.h"

namespace kamata::v1 {

namespace setup_layout {
inline constexpr std::uint32_t kHub = spec_layout::kHub;
inline constexpr std::uint32_t kModelPointers = 0x1DE6440, kModelPointerStride = 16, kModelInEntry = 4;  // the pointer to car `i`'s entry, and the model block's pointer in it
inline constexpr std::uint32_t kStartGridPointer = kHub + 0x370, kTimeLimitPointer = kHub + 0x384, kTimeLimitCount = kHub + 0x388;
inline constexpr std::uint32_t kZonePointer = kHub + 0x390, kZoneLimitPointer = kHub + 0x394;  // the zones the rules test (8 bytes each) and the limits row (4 words)
inline constexpr std::uint32_t kFinishRankTable = 0x3054B8;  // the table the finish's voice limit is read from (entry 0: the menu words are zero in both recordings)
inline constexpr std::uint32_t kEntries = kHub + 0x1A0, kEntryStride = 32;  // a car's entry: its model number first
}  // namespace setup_layout

// The creation's floats from the data section (gp - 0x7950, - 0x794C, - 0x7948, - 0x7934).
inline sim::CreationConstants creationConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7950), call.readFloat(gp - 0x794C), call.readFloat(gp - 0x7948), call.readFloat(gp - 0x7934)};
}

inline void loadSetupConstants(Call& call, sim::GameConstants& constants) {
  const std::uint32_t gp = call.globalPointer();
  constants.locate = globals::locateWorld(call).constants;
  constants.creation = creationConstants(call);
  constants.slipstreamOther = call.readFloat(gp - 0x79D0);
  constants.slipstreamFirst = call.readFloat(gp - 0x79CC);
  constants.slipstreamSecond = call.readFloat(gp - 0x79C8);
}

// The tables the set-up reads: the model block of every car number, the start line, the line-up limits, the class count and the first time-limit byte. A table
// whose pointer is zero is left empty (the oracle's snapshots have no line-up table and no time-limit table).
inline void loadSetupData(Call& call, sim::SimData& data) {
  using namespace setup_layout;
  for (std::uint32_t i = 0; i < data.carModels.size(); ++i) {
    const std::uint32_t entry = call.readU32(kModelPointers + kModelPointerStride * i);
    if (entry == 0) continue;
    const std::uint32_t model = call.readU32(entry + kModelInEntry);
    if (model != 0) data.carModels[i] = readRecord<sim::CarModel>(call, model, kCarModelMap);
  }
  if (const std::uint32_t block = call.readU32(kStartGridPointer); block != 0) {
    sim::StartGrid& grid = data.startGrid;
    grid.firstWord = call.readS32(block);
    grid.gates = {call.readS32(block + 4), call.readS32(block + 8)};
    grid.secondWord = call.readS32(block + 0xC);
    for (std::uint32_t i = 0; i < grid.gaps.size(); ++i) grid.gaps[i] = static_cast<std::int16_t>(call.readU16(block + 0x20 + 2 * i));
    for (std::uint32_t i = 0; i < grid.slots.size(); ++i) {
      const std::uint32_t at = block + 0x50 + 16 * i;
      grid.slots[i] = {call.readFloat(at), call.readFloat(at + 8), call.readFloat(at + 0xC)};
    }
  }
  if (const std::uint32_t zones = call.readU32(setup_layout::kZonePointer); zones != 0)
    for (std::uint32_t i = 0; i < sim::kRuleZones; ++i) data.rules.zones[i] = {call.readS32(zones + 8 * i), call.readS32(zones + 8 * i + 4)};
  if (const std::uint32_t limits = call.readU32(setup_layout::kZoneLimitPointer); limits != 0)
    for (std::uint32_t i = 0; i < sim::kRuleZones; ++i) data.rules.zoneLimits[i] = call.readS32(limits + 4 * i);
  data.rules.finishRankLimit = call.readS32(setup_layout::kFinishRankTable);
  if (const std::uint32_t table = call.readU32(spec_layout::kLineUpTablePointer); table != 0)
    for (std::uint32_t i = 0; i < data.lineUp.size(); ++i) data.lineUp[i] = {call.readS32(table + 8 * i), call.readS32(table + 8 * i + 4)};
  if (const std::uint32_t table = call.readU32(spec_layout::kClassTablePointer); table != 0) data.classCount = call.readS32(table);
  if (const std::uint32_t table = call.readU32(kTimeLimitPointer); table != 0) {
    data.timeLimitMinutes = call.readU8(table);
    // 0x213C18 stores the table's length (9 in the oval, 0x129 in the 99 Trial; 0 where the forced loads of the first K6 recordings bypassed it: no extension then).
    const std::int32_t count = call.readS32(kTimeLimitCount);
    for (std::int32_t i = 0; i > -1 && i < count && i < 0x400; ++i) data.rules.timeExtensions.push_back(call.readU8(table + static_cast<std::uint32_t>(i)));
  }
  loadSetupConstants(call, data.constants);
}

// The words of the hub that the menu and the loader store (setup-and-seed.md 2.2), as the snapshot has them after the set-up. The line-up's first count is
// read from the snapshot after the line-up has set it: the modes that read it as the menu left it (a count of 100 or more) are not in the recordings.
inline sim::RaceConfig loadRaceConfig(Call& call) {
  using namespace setup_layout;
  sim::RaceConfig config;
  config.mode = sim::checkedRaceMode(call.readS32(kHub));
  config.difficulty = call.readS32(kHub + 0x8);
  config.classWord = call.readS32(kHub + 0xC);
  config.reverse = call.readU32(kHub + 0x10);
  config.surfaceWord = call.readU32(kHub + 0x18);
  config.courseSub = call.readS32(kHub + 0x1C);
  config.lapThreshold = call.readS32(kHub + 0x2C);
  config.carCount = call.readS32(kHub + 0x34);
  config.rampWord = call.readU32(kHub + 0x364);
  config.rubberBandSwitch = call.readU32(kHub + 0x368);
  config.bestLap = call.readS32(kHub + 0xCB4);
  for (std::uint32_t k = 0; k < config.bestSections.size(); ++k) config.bestSections[k] = call.readS32(kHub + 0xCB8 + 4 * k);   // 0x1DC0998..: what 0x27FCD8 left
  config.checkpointRace = call.readU32(kHub + 0x14);
  config.trackChoice = call.readS32(kHub + 0xA44 + 0x450);
  return config;
}

}  // namespace kamata::v1
