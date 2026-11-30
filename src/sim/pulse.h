#pragma once
// 0x206158: a pulse that runs for a while and moves one of two values toward its target: in mode 0 by a triangular profile of the
// time left, in mode 1 by a constant rate. When the pulse ends the value rests at its target; between pulses a cooldown runs
// down. Ported from the instruction order. The role is assumed from the arithmetic (the car's four wheels on the ground make the
// pulse advance); the names say what each value does in it. A pure function of values; where the values live is in
// tests/v1/thunks/thunk_206158.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "sim/lane.h"
#include "sim/wheel.h"

namespace kamata::sim {

struct PulseState {
  float targetA;
  float valueA;
  float targetB;
  float valueB;
  float remaining;  // seconds of the pulse left; 0 when there is none
  float cooldown;
};

struct PulseInputs {
  std::uint32_t mode;  // 0 and 1; any other mode does nothing
  std::int32_t wheelsDown;  // the pulse advances only when all four wheels are down
  float dt;
  float length;        // mode 0: the pulse's length in seconds
  float rate;          // mode 0: the area under the profile; mode 1: the step per tick
};

namespace pulse_detail {

// The value is held at its target once it has reached or passed it in the direction of the step, which ends the pulse; a pulse
// whose time has run out rests at the target too.
inline void arrive(float& value, float& remaining, float target, float step) {
  if (0.0f < step) {
    if (target <= value) {
      value = target;
      remaining = 0.0f;
    }
  } else if (step < 0.0f) {
    if (value <= target) {
      value = target;
      remaining = 0.0f;
    }
  }
  if (remaining <= 0.0f) {
    remaining = 0.0f;
    value = target;
  }
}

}  // namespace pulse_detail

inline PulseState updatePulse(PulseState s, const PulseInputs& in) {
  using namespace pulse_detail;
  if (in.mode == 0) {
    if (0.0f < s.remaining) {
      const float half = in.length * 0.5f;
      const float base = (in.rate / in.length) * in.dt;
      const float profile = (half < s.remaining ? in.length - s.remaining : s.remaining) / half;
      const float step = (base + base) * profile;
      if (allWheelsDown(in.wheelsDown)) {
        s.valueA = s.valueA + step;
        s.remaining = s.remaining - in.dt;
      }
      arrive(s.valueA, s.remaining, s.targetA, step);
    } else {
      s.cooldown = s.cooldown - in.dt;
      if (s.cooldown < 0.0f) s.cooldown = 0.0f;
    }
  } else if (in.mode == 1) {
    s.valueA = 0.0f;
    s.targetA = 0.0f;
    if (0.0f < s.remaining) {
      if (allWheelsDown(in.wheelsDown)) {
        s.remaining = s.remaining - in.dt;
        s.valueB = s.valueB + in.rate;
      }
      arrive(s.valueB, s.remaining, s.targetB, in.rate);
    } else {
      s.cooldown = s.cooldown - in.dt;
      if (s.cooldown < 0.0f) s.remaining = 0.0f;  // as the original: mode 0 clamps the cooldown here instead
    }
  }
  return s;
}

// What 0x204DB8 (first entry) sets a pulse up with, and the mode, length and rate that updatePulse then reads.
struct PulseSetup {
  PulseState state;
  std::uint32_t mode;
  float length;
  float rate;
};

// The car's place in its lane (lane.h lanePosition reads these), needed only for kind 0.
struct LanePlace {
  float lateral;
  float center;
  float left;
  float right;
};

struct PulseSetupInputs {
  std::int32_t kind;      // 0: from the car's lane position, 1: toward the pulse's second target, other: only the note
  LanePlace lane;         // kind 0 from another mode
  float startValue;       // kind 1: the second value starts from this when the pulse changes mode
  float dt;
};

struct PulseSetupResult {
  PulseSetup setup;
  bool planned;           // the car notes that a pulse was set up (not when kind 0 finds the pulse already in mode 0)
};

namespace pulse_detail {
constexpr float kUnit = 1.0f;
}  // namespace pulse_detail

inline PulseSetupResult setUpPulse(PulseSetup s, const PulseSetupInputs& in) {
  using namespace pulse_detail;
  if (in.kind == 0) {
    if (s.mode == 0) return {s, false};
    s.mode = 0;
    s.state.targetA = 0.0f;
    s.state.remaining = kUnit;
    s.state.valueA = lanePosition(in.lane.lateral, in.lane.center, in.lane.left, in.lane.right);
    s.length = kUnit;
    s.rate = s.state.targetA - s.state.valueA;
  } else if (in.kind == 1) {
    if (s.mode != 1) {
      s.mode = 1;
      s.state.valueB = in.startValue;
    }
    s.rate = s.state.targetB - s.state.valueB;
    const float distance = s.rate < 0.0f ? -s.rate : s.rate;
    s.state.remaining = distance + kUnit;
    s.rate = (s.rate / s.state.remaining) * in.dt;
  }
  return {s, true};
}

}  // namespace kamata::sim
