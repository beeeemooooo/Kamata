#pragma once
// 0x212F38: the gear selection of a car: a shift in progress is timed out, the pad's two shift buttons choose a gear in manual
// mode, and in automatic mode the gear goes up when the revs reach the gear's limit under load and down when the lower gear's
// revs would still be in the torque curve's range. Ported from the instruction order. The roles are assumed from the arithmetic;
// the names say what each value does in it. A pure function of values; the engine data's tables are lookups by gear. A lookup may
// answer a gear it has no word for with a stand-in and note it: the kernel goes on and the caller discards the result (stepCarGearbox,
// gearbox_stage.h, which fills the inputs from the car and the engine data).
#include <concepts>
#include <cstdint>

#include "sim/wheel.h"

namespace kamata::sim {

enum class ShiftState : std::int32_t { None = 0, Up = 1, Down = 2, Ending = 3 };

// What the function keeps between ticks.
struct GearboxState {
  ShiftState shiftState;
  std::int32_t shiftTimer;  // ticks left of the shift
  std::int32_t gear;
  float engagement;         // 0 while a shift starts, then 1
};

// The game's float constants the function reads (globals).
struct GearboxConstants {
  float loadThreshold;
  float slipThreshold;
  float boostThreshold;
  float revsDivisorUp;     // the divisor when the downshift is checked the first time
  float revsDivisorDown;   // the same the second time
};

struct GearboxInputs {
  GearboxConstants constants;
  std::int32_t gameMode;
  std::int32_t counter;        // the count of wheels on the ground: all four for an automatic upshift
  bool manual;                 // the pad chooses the gear
  bool shiftUp;                // manual mode: the pad's up button
  bool shiftDown;
  float dt;
  float wheelSpeed;
  float drivenSpeed;
  float revs;
  float load;                  // gated against loadThreshold
  float slipRate;
  float boost;
  float idle;                  // engine data
  float drive;
  float downshiftRevs;         // engine data: at or below these revs the gear goes down
  std::int32_t gearCount;
};

namespace gearbox_detail {
constexpr std::int32_t kShiftTicks = 12;       // a shift lasts this many ticks
constexpr std::int32_t kEndingTicks = 11;      // the state ends when the timer is below this
constexpr float kSettleSpeed = 20.0f;          // the wheels and the engine agree within this
constexpr float kDownshiftMargin = 500.0f;     // the lower gear's revs must be this far below the gear's limit
constexpr float kRevsPerSecond = 60.0f;
}  // namespace gearbox_detail

// `shiftRevs(g)` and `ratio(g)` are the engine data's tables by gear, `curve(x, offset)` the torque curve at x for the revs
// `offset` (0x213338).
template <class ShiftRevs, class Ratio, class Curve>
  requires std::invocable<ShiftRevs, std::int32_t> && std::invocable<Ratio, std::int32_t> && std::invocable<Curve, float, float>
GearboxState updateGearbox(GearboxState s, const GearboxInputs& in, ShiftRevs shiftRevs, Ratio ratio, Curve curve) {
  using namespace gearbox_detail;
  const std::int32_t gear0 = s.gear;
  // The revs the engine would have in the next lower gear, and whether that is better than now.
  const auto downshiftWins = [&](float divisor) {
    const float revsLower = ((in.drivenSpeed * (ratio(gear0 - 1) * in.drive)) * kRevsPerSecond) / divisor + in.idle;
    const float torqueLower = curve(revsLower, in.revs);
    return revsLower < shiftRevs(gear0) - kDownshiftMargin && curve(in.revs, in.revs) < torqueLower;
  };

  if (s.shiftState != ShiftState::None) {
    if (in.gameMode < 2) {
      s.shiftState = ShiftState::None;
    } else {
      const float acceleration = (in.wheelSpeed - in.drivenSpeed) / in.dt;
      const bool settled = acceleration < 0.0f ? -acceleration < kSettleSpeed : acceleration < kSettleSpeed;
      const bool ended = s.shiftState == ShiftState::Up ? -kSettleSpeed < acceleration : acceleration < kSettleSpeed;
      if (settled || ended) {
        s.shiftState = ShiftState::Ending;
        s.engagement = 1.0f;
      }
      s.shiftTimer = s.shiftTimer - 1;
      if (s.shiftTimer <= 0) {
        s.shiftState = ShiftState::None;
        s.engagement = 1.0f;
      } else if (s.shiftTimer < kEndingTicks && s.shiftState == ShiftState::Ending) {
        s.shiftState = ShiftState::None;
      }
    }
  } else {
    if (in.manual) {
      if (in.shiftUp) s.gear = gear0 + 1;
      else if (in.shiftDown) s.gear = gear0 - 1;
    } else if (0.0f < s.engagement) {
      if (in.constants.loadThreshold < in.load) {
        if (shiftRevs(gear0) <= in.revs) {
          if (allWheelsDown(in.counter) && in.constants.slipThreshold < in.slipRate &&
              in.constants.boostThreshold < in.boost)
            s.gear = gear0 + 1;
        } else if (0 < gear0 && downshiftWins(in.constants.revsDivisorUp)) {
          s.gear = gear0 - 1;
        }
      }
      if (s.gear == gear0) {
        if (in.revs <= in.downshiftRevs) s.gear = gear0 - 1;
        else if (0 < gear0 && downshiftWins(in.constants.revsDivisorDown)) s.gear = gear0 - 1;
      }
    }
    const std::int32_t last = in.gearCount - 1;
    if (last < s.gear) s.gear = last;
    if (s.gear < 0) s.gear = 0;
  }
  if (gear0 != s.gear) {
    s.shiftState = s.gear < gear0 ? ShiftState::Down : ShiftState::Up;
    s.engagement = 0.0f;
    s.shiftTimer = kShiftTicks;
  }
  return s;
}

}  // namespace kamata::sim
