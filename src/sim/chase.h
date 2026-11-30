#pragma once
// 0x205AF0: when a computer-driven car should start a pulse toward the leader's lateral position (pulse.h, kind 1), and when it
// should hold or release its brake counter (driver_input.h). Ported from the instruction order. The roles are assumed from the
// arithmetic; the names say what each value does in it. A pure function of values; the pulse is set up by the caller, in the
// order the result says; where the values live is in chase_stage.h and docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/race_mode.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"

namespace kamata::sim {

struct ChaseInputs {
  core::RaceMode raceMode;
  bool pulsePlanned;          // the car already has a pulse planned this tick
  bool pulseBlocked;
  float opening;              // the car's value that must be above the game's threshold
  float openingThreshold;
  float closing;              // the car's value in the bands (-10, 0], (0, 1.5] and (1.5, 4)
  std::int32_t carClass;
  std::int32_t variant;       // class 17 only counts when this is 0
  bool followsLeader;         // the car's target is the leader
  std::int32_t distance;      // the car's distance value to the leader
  float lateral;              // the car's lateral position, and the leader's
  float leaderLateral;
  std::int32_t brakeCounter;
  float speed;
  float nearSpeed;            // the game's speed threshold
  std::int32_t lap;
  std::int32_t lapThreshold;
  std::int32_t place;
};

struct ChaseResult {
  bool firstPulse;            // set up a pulse toward the leader
  bool secondPulse;           // and again
  bool setBrakeCounter;
  std::int32_t brakeCounter;
};

namespace chase_detail {
constexpr float kBandLow = -10.0f;
constexpr float kBandMid = 1.5f;
constexpr float kBandHigh = 4.0f;
constexpr std::int32_t kFarGap = -0x1193;
constexpr std::int32_t kNearGap = -0x671;
constexpr float kSameLane = 2.0f;
constexpr std::int32_t kHoldTicks = 0x3C;
}  // namespace chase_detail

inline ChaseResult chase(const ChaseInputs& in) {
  using namespace chase_detail;
  ChaseResult out{};
  if (!chaseRunsInRaceMode(in.raceMode)) return out;
  if (in.pulsePlanned || in.pulseBlocked) return out;
  if (!(in.openingThreshold < in.opening)) return out;
  bool start;
  if (0.0f < in.closing) start = kBandMid < in.closing && in.closing < kBandHigh;
  else start = kBandLow < in.closing;
  out.firstPulse = start;
  const bool following = in.carClass == kFollowingClass || (in.carClass == kVariantClass && in.variant == 0);
  if (!(following || in.carClass == kBlockingClass) || !in.followsLeader) return out;
  if (!(in.distance < kFarGap)) out.secondPulse = true;
  if (following) {
    if (!(in.distance < kNearGap)) {
      float apart = in.lateral - in.leaderLateral;
      if (apart < 0.0f) apart = -apart;
      if (apart < kSameLane && in.brakeCounter == 0 && in.nearSpeed < in.speed) {
        out.setBrakeCounter = true;
        out.brakeCounter = kHoldTicks;
      }
    }
    if (!(in.lap < in.lapThreshold) && !(in.place < kLeadingPlaces)) {
      out.setBrakeCounter = true;
      out.brakeCounter = -kHoldTicks;
    }
  }
  return out;
}

}  // namespace kamata::sim
