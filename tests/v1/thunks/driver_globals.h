#pragma once
// Words of the game's data that the functions of conversion group B (the computer driver and its aim) read: the lane table, the course nodes'
// room, the race words, the other cars the stages look at, the players' status table, the rev band's globals and the engine data's two floats;
// named once (docs/behaviour/simstate.md 7.6). A header of the group's own,
// because the groups touch no shared file; the headers merge when the groups are done.
#include <cstddef>
#include <cstdint>

#include "car_body_map.h"
#include "car_map.h"
#include "core/vec4.h"
#include "course_layout.h"
#include "course_globals.h"
#include "engine_data_map.h"
#include "engine_globals.h"
#include "globals_fields.h"
#include "pedal_globals.h"
#include "segment_record.h"
#include "sim/aim_stage.h"
#include "sim/autopilot_stage.h"
#include "sim/avoid_stage.h"
#include "sim/catch_up_stage.h"
#include "sim/chase_stage.h"
#include "sim/cornering_push_stage.h"
#include "sim/driver_input_stage.h"
#include "sim/drivetrain_stage.h"
#include "sim/lane.h"
#include "sim/look_ahead_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/rev_band.h"
#include "sim/swerve_stage.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kLaneTable = 0x1DC0058;       // the word that points at the lane table: 0x20 bytes a node, from the node 0
inline constexpr std::uint32_t kCourseNodesFromGp = 0x5920;  // the word that points at the course's nodes: 0x28 bytes each
inline constexpr std::uint32_t kFrameCounter = world::kWorld + 0x8, kRandomFractionDivisorFromGp = 0x7A5C;  // the divisor the game's random fractions share

inline std::uint32_t laneRecord(Call& call, std::int32_t node) { return call.readU32(kLaneTable) + static_cast<std::uint32_t>(node) * course_layout::lane::kStride; }

// The offsets in a lane record (0x20 bytes) of what group B reads: the angle, the step's base and factor (look-ahead), the centre and the room to each side.

// The lane of a node: the centre and the room to each side.
inline sim::LaneEntry laneEntry(Call& call, std::int32_t node) {
  const std::uint32_t lane = laneRecord(call, node);
  return {call.readFloat(lane + course_layout::lane::kCenter), call.readFloat(lane + course_layout::lane::kLeft), call.readFloat(lane + course_layout::lane::kRight)};
}
inline float laneCenter(Call& call, std::int32_t node) { return call.readFloat(laneRecord(call, node) + course_layout::lane::kCenter); }

// The look-ahead's steps: of the lane table and of the course nodes (the angle at +0x18, the length at +0x1C, the factor at +0x20; the node record is also
// read by segment_record.h, which calls the factor `taper`).
inline sim::LaneStep laneStep(Call& call, std::int32_t node) {
  const std::uint32_t lane = laneRecord(call, node);
  return {call.readFloat(lane + course_layout::lane::kAngle), call.readFloat(lane + course_layout::lane::kBase), call.readFloat(lane + course_layout::lane::kFactor), call.readFloat(lane + course_layout::lane::kLeft),
          call.readFloat(lane + course_layout::lane::kRight)};
}
inline sim::LookAheadGlobals lookAheadGlobals(Call& call) { return {courseRunsReverse(call), nodeCount(call)}; }

// The room of a course node on each side: +0x10 and +0x14.
inline sim::NodeRoom nodeRoom(Call& call, std::int32_t node) {
  const sim::SegmentRecord record = readSegmentRecord(call, static_cast<std::uint32_t>(node));
  return {record.leftRoom, record.rightRoom};  // the negative side, then the positive
}

// The race words of the course record (world::kCourse): the race mode is its first word, +0x2C the lap threshold and +0x38 the first of the players' cars
// (the table the autopilot and the player sound also walk: autopilot_record.h, player_sound_record.h). The functions of this group call that car "the
// leader": assumed from the arithmetic (the blocking class pulses when it is close behind, the catch-up compares its score), not confirmed.
inline constexpr std::uint32_t kRaceMode = world::kCourse, kRaceLaps = world::kCourse + 0x2C, kLeaderCar = world::kCourse + 0x38;
// The floats the avoidance scales its two lists by and the chase compares with (the opening and the speed), from the global pointer.
inline constexpr std::uint32_t kFirstScaleFromGp = 0x7CE0, kSecondScaleFromGp = 0x7CDC, kOpeningThresholdFromGp = 0x7CD8, kNearSpeedFromGp = 0x7CD4;

inline sim::AvoidGlobals avoidGlobals(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kFirstScaleFromGp), call.readFloat(gp - kSecondScaleFromGp)};
}
inline sim::ChaseConstants chaseConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kOpeningThresholdFromGp), call.readFloat(gp - kNearSpeedFromGp)};
}
inline sim::CatchUpGlobals catchUpGlobals(Call& call) { return {sim::checkedRaceMode(call.readS32(kRaceMode)), call.readU32(kLeaderCar), call.readS32(kRaceLaps)}; }

// Another car, read where a stage asks for it: the members of the car record that the stage needs, at the places the car's map gives them. The footprint's
// corners 0 and 2 are the car's reach along the track (extentGap); the z lane is the one the game reads.
inline sim::NeighbourCar neighbourCar(Call& call, std::uint32_t car) {
  constexpr std::uint32_t kForward = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, footprint[0]) + offsetof(core::Vec4, z),
                          kBackward = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, footprint[2]) + offsetof(core::Vec4, z);
  return {call.readFloat(car + kForward), call.readFloat(car + kBackward), call.readFloat(car + KAMATA_GAME_OFFSET(kCarMap, sim::Car, lateral))};
}
inline sim::LeaderCar leaderCar(Call& call, std::uint32_t car) {
  return {call.readFloat(car + KAMATA_GAME_OFFSET(kCarMap, sim::Car, lateral)), call.readFloat(car + KAMATA_GAME_OFFSET(kCarMap, sim::Car, laneFraction))};
}
inline std::int32_t carScore(Call& call, std::uint32_t car) { return call.readS32(car + KAMATA_GAME_OFFSET(kCarMap, sim::Car, trackKey)); }

// The engine data the car points at, through its map: the redline and the last of the shift revs (the downshift revs).
inline sim::EngineBand engineBand(Call& call, std::uint32_t engineData) {
  const sim::EngineData engine = readRecord<sim::EngineData>(call, engineData, kEngineDataMap);
  return {engine.redline, sim::downshiftRevs(engine)};
}

// The swerve planner's words (0x206898, also run by 0x206C98): the direction and node count of the course and the scale and offset of the random amount
// (the divisor of the random fractions is the world's); the look-ahead is the float at +8 of the record a car's `spec` points at, and the nodes' lengths and
// angles are at +0x1C and +0x18 of their records.
inline constexpr std::uint32_t kRandomDrawScaleFromGp = 0x7CC0;  // the scale of the lane planning's target draw (0x205FE8)
inline constexpr std::uint32_t kAmountScaleFromGp = 0x7C84, kAmountOffsetFromGp = 0x7C80;
inline sim::SwerveConstants swerveConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kAmountScaleFromGp), call.readFloat(gp - kAmountOffsetFromGp)};
}
inline float lookAheadOf(Call& call, std::uint32_t record) { return call.readFloat(record + 8); }
inline float nodeLength(Call& call, std::int32_t node) { return readSegmentRecord(call, static_cast<std::uint32_t>(node)).length; }
inline float nodeAngle(Call& call, std::int32_t node) { return readSegmentRecord(call, static_cast<std::uint32_t>(node)).angle; }

// The computer driver's pad word (0x206C98): the speeds and scale of the throttle rules.
inline constexpr std::uint32_t kBrakeAboveSpeedFromGp = 0x7C78, kSlowSpeedFromGp = 0x7C74, kSlowOffsetFromGp = 0x7C70, kSlowScaleFromGp = 0x7C6C;
inline sim::DriverInputConstants driverInputConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kBrakeAboveSpeedFromGp), call.readFloat(gp - kSlowSpeedFromGp), call.readFloat(gp - kSlowOffsetFromGp),
          call.readFloat(gp - kSlowScaleFromGp), swerveConstants(call)};
}

// The aim (0x204728, 0x207060): the scale of the lane shifts, and the wrap constants and divisors of the tracked angle's follow.
inline constexpr std::uint32_t kLaneShiftScaleFromGp = 0x7D14;
inline sim::AimConstants aimConstants(Call& call) { return {call.readFloat(call.globalPointer() - kLaneShiftScaleFromGp)}; }
inline sim::FollowAimConstants followAimConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const auto constant = [&](std::uint32_t below) { return call.readFloat(gp - below); };
  const auto wrap = [&](std::uint32_t first) {
    return sim::WrapBounds{.high = constant(first), .highBy = constant(first - 4), .low = constant(first - 8), .lowBy = constant(first - 12)};
  };
  return {aimConstants(call),
          {.trackedWrap = wrap(0x7C54),
           .aheadOffset = constant(0x7C44),
           .aheadWrap = wrap(0x7C40),
           .rateDivisor = constant(0x7C30),
           .rateWrap = wrap(0x7C2C),
           .slowDivisor = constant(0x7C1C)}};
}
// The autopilot (0x211388): the course's direction word (its low half is copied to the car), the node count and the float the car's sideways value is scaled by.
inline constexpr std::uint32_t kSidewaysScaleFromGp = 0x7A94;
inline sim::AutopilotGlobals autopilotGlobals(Call& call) {
  return {static_cast<std::uint16_t>(call.readU16(kCourseDirectionWord)), nodeCount(call), call.readFloat(call.globalPointer() - kSidewaysScaleFromGp)};
}

// The cornering push (0x2023E0): the seven constants of the game (gp - 0x7DF8 .. gp - 0x7DE0) and the three numbers of the car's tuning record.
inline sim::CorneringConstants corneringConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7DF8), call.readFloat(gp - 0x7DF4), call.readFloat(gp - 0x7DF0), call.readFloat(gp - 0x7DEC),
          call.readFloat(gp - 0x7DE8), call.readFloat(gp - 0x7DE4), call.readFloat(gp - 0x7DE0)};
}
inline sim::CorneringTuning corneringTuning(Call& call, std::uint32_t record) {
  return {call.readFloat(record + 0xF8), call.readFloat(record + 0xF4), call.readFloat(record + 0xFC)};
}

// The drivetrain step (0x206EC0): the engine's, the gearbox's and the pedals' words (engine_globals.h, pedal_globals.h) and the launch assist's
// (gp - 0x7C64 .. gp - 0x7C58, the time step being the world's), whose tuning record has the limit at +0x10C and the share at +0x110.
inline sim::DrivetrainConstants drivetrainConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {engineConstants(call),
          gearboxConstants(call),
          throttleConstants(call),
          brakeConstants(call),
          {call.readFloat(gp - 0x7C64), call.readFloat(gp - 0x7C68), call.readFloat(gp - 0x7C60), call.readFloat(gp - 0x7C5C), call.readFloat(gp - 0x7C58)}};
}
inline sim::LaunchTuning launchTuning(Call& call, std::uint32_t record) { return {call.readFloat(record + 0x10C), call.readFloat(record + 0x110)}; }


}  // namespace kamata::v1::globals
