#pragma once
// The computer driver's pulse over the car record: setting one up (0x204DB8, called by the avoidance, the chase and 0x205D38) and stepping it (0x206158).
// The arithmetic is pulse.h's; the fields the stages read and write are named in docs/behaviour/car-fields.tsv. The pulse's length shares its word
// with a latch of the steering (0x20FFA8), so the record holds it raw and the stages view it as a float (simstate 7.1).
#include <bit>
#include <cstdint>

#include "sim/car_record.h"
#include "sim/lane.h"
#include "sim/pulse.h"

namespace kamata::sim {

namespace pulse_stage_detail {
inline PulseState pulseOf(const Car& car) {
  return {car.pulseTarget, car.pulseValue, car.pulseSecondTarget, car.pulseSecondValue, car.pulseRemaining, car.pulseCooldown};
}
}  // namespace pulse_stage_detail

// 0x206158: the pulse of `car` for a tick of `dt`: it advances only while the car's four wheels are down. The six state words are all stored, as
// the original stores a word only when it changes and the value is then the one it had.
inline void stepCarPulse(Car& car, float dt) {
  const PulseInputs in{car.pulseMode, static_cast<std::int32_t>(car.wheelCounts.wheelsDown), dt, std::bit_cast<float>(car.pulseLengthWord), car.pulseRate};
  const PulseState out = updatePulse(pulse_stage_detail::pulseOf(car), in);
  car.pulseTarget = out.targetA;
  car.pulseValue = out.valueA;
  car.pulseSecondTarget = out.targetB;
  car.pulseSecondValue = out.valueB;
  car.pulseRemaining = out.remaining;
  car.pulseCooldown = out.cooldown;
}

// 0x204DB8: a pulse is set up on `car`: kind 0 returns toward the lane (the lane of the car's node is asked only when the pulse is already running
// in another mode: `laneAt(node)` gives the lane table's entry), kind 1 goes to the second target, any other only notes it. The original stores
// the second target and the cooldown never, and the planned word only when a pulse was set up.
template <class LaneAt>
void setUpCarPulse(Car& car, std::int32_t kind, float dt, LaneAt laneAt) {
  const PulseSetup before{pulse_stage_detail::pulseOf(car), car.pulseMode, std::bit_cast<float>(car.pulseLengthWord), car.pulseRate};
  PulseSetupInputs in{kind, {}, car.laneFraction, dt};
  if (kind == 0 && before.mode != 0) {
    const LaneEntry lane = laneAt(car.node);
    in.lane = {car.lateral, lane.center, lane.left, lane.right};
  }
  const PulseSetupResult result = setUpPulse(before, in);
  car.pulseMode = result.setup.mode;
  car.pulseTarget = result.setup.state.targetA;
  car.pulseValue = result.setup.state.valueA;
  car.pulseSecondValue = result.setup.state.valueB;
  car.pulseRemaining = result.setup.state.remaining;
  car.pulseLengthWord = std::bit_cast<std::uint32_t>(result.setup.length);
  car.pulseRate = result.setup.rate;
  if (result.planned) car.pulsePlanned = 1;
}

}  // namespace kamata::sim
