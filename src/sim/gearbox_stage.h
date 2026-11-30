#pragma once
// 0x212F38 over the car record and the engine data it points at: the gear of a car (gearbox.h has the arithmetic, engine_data.h the torque curve it
// asks four times, which the original does by calling 0x213338). The fields are named in docs/behaviour/car-fields.tsv and fields-engine-data.md.
// The kernel keeps its flat inputs (three sources, simstate.md 7.2).
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/engine_data.h"
#include "sim/gearbox.h"
#include "sim/world.h"

namespace kamata::sim {

// The pad's two shift buttons (only read, and only meaningful, in manual mode).
struct ShiftButtons {
  bool up, down;
};

// The shift buttons of a pad word (bit 0x4000 up, 0x8000 down), read only for a car in manual mode: `padWord()` is asked only then, as the original reads the
// word only then.
template <class PadWord>
ShiftButtons shiftButtonsOf(const CarBody& body, PadWord&& padWord) {
  if (body.manual == 0) return {};
  const std::uint16_t pad = padWord();
  return {(pad & 0x4000u) != 0, (pad & 0x8000u) != 0};
}

// A shift or a new gear, or nothing. A lookup of a gear outside the tables is answered with 0 and reported: the kernel goes on and its result is
// thrown away, nothing is stored (the contract of updateGearbox's lookups, gearbox.h).
inline GearTableRead stepCarGearbox(Car& car, const CarBody& body, const EngineData& data, const GearboxConstants& constants, const World& world, ShiftButtons buttons) {
  GearboxInputs in{};
  in.constants = constants;
  in.gameMode = world.gameMode;
  in.counter = static_cast<std::int32_t>(car.wheelCounts.wheelsDown);
  in.manual = body.manual != 0;
  in.shiftUp = buttons.up;
  in.shiftDown = buttons.down;
  in.dt = world.timeStep;
  in.wheelSpeed = car.wheelSpeed;
  in.drivenSpeed = car.drivenSpeed;
  in.revs = car.revs;
  in.load = car.load;
  in.slipRate = car.slipRate;
  in.boost = car.progressBoost;
  in.idle = data.idle;
  in.drive = data.driveScale;
  in.downshiftRevs = downshiftRevs(data);
  in.gearCount = data.gearCount;
  const GearboxState state{static_cast<ShiftState>(car.shiftState), static_cast<std::int32_t>(car.shiftTimer), static_cast<std::int32_t>(car.gear),
                           car.engagement};
  bool outside = false;
  const auto word = [&outside](const std::array<float, kMaxGears>& table, std::int32_t gear) {
    if (!gearInTables(static_cast<std::uint32_t>(gear))) {
      outside = true;
      return 0.0f;
    }
    return table[static_cast<std::size_t>(gear)];
  };
  const GearboxState out = updateGearbox(
      state, in, [&](std::int32_t gear) { return word(data.shiftRevs, gear); }, [&](std::int32_t gear) { return word(data.gearRatios, gear); },
      [&](float x, float revs) { return torqueCurveAt(data, x, revs); });
  if (outside) return GearTableRead::GearOutsideTables;
  car.shiftState = static_cast<std::uint32_t>(out.shiftState);
  car.shiftTimer = static_cast<std::uint32_t>(out.shiftTimer);
  car.gear = static_cast<std::uint32_t>(out.gear);
  car.engagement = out.engagement;
  return GearTableRead::Done;
}

}  // namespace kamata::sim
