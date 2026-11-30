#pragma once
// Words of the game's data that the stages bound for `sim::step` read and that a thunk used to read in its own file: named once, so that the thunk and the
// loader of `SimData` (tests/v1/sim_data_load.h) read the same words (docs/behaviour/simstate.md 7.6).
#include <cstdint>

#include "course_globals.h"
#include "driver_globals.h"
#include "player_snapshot_io.h"
#include "sim/dump_timer_stage.h"
#include "sim/excursion_stage.h"
#include "sim/body_stage.h"
#include "sim/lane_plan_stage.h"
#include "sim/orientation_stage.h"
#include "sim/ground_stage.h"
#include "sim/spin_stage.h"
#include "sim/pulse_target_stage.h"
#include "sim/player_snapshot_stage.h"
#include "sim/road_alignment.h"
#include "thunk.h"

namespace kamata::v1::globals {

// The ceilings the status slots step towards (0x2289F8): a float for each value of a slot's index byte, static data of the game.
inline constexpr std::uint32_t kStatusCeilingTable = 0x2F55F0;

// 0x205FE8: what the two soonest values start at (static data) and the scale of the target draw (the divisor is the world's).
inline constexpr std::uint32_t kStartingGap = 0x333B10;
inline sim::LanePlanGlobals lanePlanGlobals(Call& call) {
  return {call.readFloat(kStartingGap), call.readFloat(call.globalPointer() - kRandomDrawScaleFromGp)};
}

// 0x209658: the release point (gp - 0x7B64); the time step is the world's.
inline sim::DumpTimerConstants dumpTimerConstants(Call& call) { return {.releaseBelow = call.readFloat(call.globalPointer() - 0x7B64)}; }

// 0x206A18: the speed floor (the time step, the course's node count and its direction are the world's).
inline sim::ExcursionConstants excursionConstants(Call& call) { return {.speedFloor = call.readFloat(call.globalPointer() - 0x7C7C)}; }

// 0x205D38: the latches and the targets of the pulse (gp - 0x7CD0 .. gp - 0x7CC4).
inline sim::PulseTargetSetup pulseTargetSetup(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {.latchOn = call.readFloat(gp - 0x7CD0), .latchOff = call.readFloat(gp - 0x7CCC), .targetFree = call.readFloat(gp - 0x7CC8), .targetLatched = call.readFloat(gp - 0x7CC4)};
}

// 0x203560: the body step's floats (gp - 0x7D98 .. gp - 0x7D58); the game's mode word is the world's.
inline sim::BodyStepConstants bodyStepConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  sim::BodyStepConstants setup{};
  setup.factor = call.readFloat(gp - 0x7D68);
  for (std::uint32_t lane = 0; lane < setup.ranges.size(); ++lane) {
    const std::uint32_t at = gp - 0x7D98 + 0x10 * lane;
    setup.ranges[lane] = {call.readFloat(at), call.readFloat(at + 4), call.readFloat(at + 8), call.readFloat(at + 12)};
  }
  setup.anglesLow = call.readFloat(gp - 0x7D60);
  setup.anglesHigh = call.readFloat(gp - 0x7D64);
  setup.forwardScale = call.readFloat(gp - 0x7D5C);
  setup.speedDivisor = call.readFloat(gp - 0x7D58);
  return setup;
}

// 0x207570: the two limits of the orientation step (gp - 0x7C18 and gp - 0x7C14).
inline sim::OrientationLimits orientationLimits(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7C18), call.readFloat(gp - 0x7C14)};
}

// 0x2086A0: the speed from which the wheels roughen, the roughness (the length of a tick, the divisor of the car's random stream and the course's
// surface word are the world's).
inline sim::WheelsGroundConstants wheelsGroundConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7B90), {call.readFloat(gp - 0x7B8C), call.readFloat(gp - 0x7B88), call.readFloat(gp - 0x7B84)}};
}

// 0x2078C8: the floats a car's class indexes (static data of the game).
inline constexpr std::uint32_t kClassUnitTable = 0x2E22E0;
inline float classUnit(Call& call, std::uint32_t carClass) { return call.readFloat(kClassUnitTable + carClass * 4); }

// The float the position is scaled by into the car's first vector (0x204520), from gp.
inline constexpr std::uint32_t kPositionScaleFromGp = 0x5910;
inline float positionScale(Call& call) { return call.readFloat(call.globalPointer() - kPositionScaleFromGp); }

// 0x203A80: the limits, the offset and the wrap of the angle (gp - 0x7D54 .. gp - 0x7D3C).
inline sim::RoadAlignmentConstants roadAlignmentConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const auto constant = [&](std::uint32_t below) { return call.readFloat(gp - below); };
  return {.movingLimit = constant(0x7D54),
          .angleOffset = constant(0x7D50),
          .angleWrap = {.high = constant(0x7D4C), .highBy = constant(0x7D48), .low = constant(0x7D44), .lowBy = constant(0x7D40)},
          .facingLimit = constant(0x7D3C)};
}

// 0x217420: the snapshot's level threshold and the excursion's limit, floor and scale.
inline sim::ExcursionMarkSetup excursionMarkSetup(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - player_snapshot::kLevelThresholdFromGp),
          {call.readFloat(gp - player_snapshot::kExcursionLimitFromGp), call.readFloat(gp - player_snapshot::kExcursionFloorFromGp),
           call.readFloat(gp - player_snapshot::kExcursionScaleFromGp)}};
}

}  // namespace kamata::v1::globals
