#pragma once
// 0x202708 (its state machine): a car's halfword state (with a halfword counter) as the car's count of wheels down moves it (assumed roles: a landing
// or a bump). State 0 adds a number to the car's acceleration upwards; state 1 goes to 2 with a counter of 30; state 2
// either goes to 3 (no wheel down) or counts the counter down to zero and then back to 0; state 3 with a wheel down asks the pad for
// a channel byte of 1. With all four wheels down a state of 2 or more goes to 0 and asks for 2. The wheels that are not at their limit take an addition
// while the state is 0 or 3 (and the four wheels are not all down). The roles are assumed. Pure function of values; where the values live is in
// src/sim/forces_stage.h (the field map: tests/v1/thunks/car_map.h) and docs/behaviour/fields-car.md.
#include <cstdint>

namespace kamata::sim {

inline constexpr std::int16_t kLandingTicks = 30;
inline constexpr std::int32_t kEndsLandingWheels = 4;  // the count of wheels down at which a state of 2 or more ends at once

struct LandingStep {
  std::int16_t state, counter;
  bool lifts;         // the acceleration upwards takes its addition
  std::int32_t pad;   // the pad byte to set (1 or 2), or 0
  bool wheelsAdd;     // the wheels that are not at their limit take their addition
};

inline LandingStep landingStep(std::int16_t state, std::int16_t counter, std::int32_t wheelsDown) {
  LandingStep out{state, counter, false, 0, false};
  if (wheelsDown == kEndsLandingWheels) {
    if (!(state < 2)) {
      out.state = 0;
      out.pad = 2;
    }
    return out;
  }
  if (state == 0) {
    out.lifts = true;
  } else {
    if (out.state == 1) {
      out.state = 2;
      out.counter = kLandingTicks;
    }
    if (out.state == 2) {
      if (wheelsDown == 0) {
        out.state = 3;
      } else if (0 < out.counter) {
        out.counter = static_cast<std::int16_t>(out.counter - 1);
      } else {
        out.state = 0;
        out.counter = 0;
      }
    }
    if (out.state == 3 && wheelsDown != 0) out.pad = 1;
  }
  out.wheelsAdd = out.state == 0 || out.state == 3;
  return out;
}

}  // namespace kamata::sim
