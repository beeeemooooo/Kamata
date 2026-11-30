#pragma once
// The part of `SimData` that comes from the game's tables and data section (docs/behaviour/simstate.md 9), made from the oracle's snapshot through a
// `Call` over the machine: the course (its four tables), the arctangent table and the constants the stages read. The constants are read by the same
// functions the thunks use (thunks/*_globals.h), so there is one source for each word. The loader of K2 replaces all of this with a read of the disc;
// until then it is a test tool, the only code that knows where each table of the course lives (simstate.md 1.4).
#include <cstddef>
#include <cstdint>

#include "sim/sim_data.h"
#include "thunk.h"
#include "thunks/course_layout.h"
#include "record_io.h"
#include "thunks/atan_table_record.h"
#include "thunks/particle_env.h"
#include "thunks/body_forces_globals.h"
#include "thunks/contact_globals.h"
#include "thunks/driver_globals.h"
#include "thunks/frame_course.h"
#include "thunks/pad_globals.h"
#include "thunks/pedal_globals.h"
#include "thunks/player_globals.h"
#include "thunks/steering_rate_globals.h"
#include "thunks/sound_map.h"
#include "thunks/course_globals.h"
#include "thunks/step_globals.h"

namespace kamata::v1 {

namespace data_layout {
// Where the course's tables are is named once, by the headers the thunks use (course_layout.h has the records).
inline constexpr std::uint32_t kAtanEntries = 16384;
}  // namespace data_layout

// The course from the tables the global pointer and the hub name. A course of no nodes stays empty.
inline void loadCourse(Call& call, sim::Course& course) {
  using namespace course_layout;
  const std::uint32_t gp = call.globalPointer();
  const std::int32_t count = globals::nodeCount(call);
  course.ring = call.readS32(gp - globals::kKeyRingFromGp);
  course.nodes.assign(count > 0 ? static_cast<std::size_t>(count) : 0, {});
  course.segments.assign(course.nodes.size(), {});
  course.lanes.assign(course.nodes.size(), {});
  course.flags.assign(course.nodes.size(), 0);
  const std::uint32_t vertices = segmentStartAddress(call, 0), segments = call.readU32(gp - globals::kCourseNodesFromGp);
  const std::uint32_t lanes = call.readU32(globals::kLaneTable), flags = call.readU32(gp - globals::kNodeFlagsFromGp);
  for (std::size_t i = 0; i < course.nodes.size(); ++i) {
    const std::uint32_t at = vertices + static_cast<std::uint32_t>(i) * node::kStride;
    course.nodes[i].point = call.readVec4(at + node::kPoint);
    for (std::uint32_t k = 0; k < sim::kLanePoints; ++k) {
      const std::uint32_t entry = at + node::kLanePoints + k * node::kLanePointStride;
      for (std::uint32_t axis = 0; axis < 3; ++axis) course.nodes[i].lanePoints[k].offset[axis] = static_cast<std::int16_t>(call.readU16(entry + 2 * axis));
      course.nodes[i].lanePoints[k].flags = static_cast<std::int16_t>(call.readU16(entry + node::kLanePointFlags));
    }
    const std::uint32_t record = segments + static_cast<std::uint32_t>(i) * segment::kStride;
    course.segments[i] = {call.readS32(record + segment::kLengthWord),  call.readFloat(record + segment::kRoadAngle),  call.readFloat(record + segment::kLeftWidth),
                          call.readFloat(record + segment::kRightWidth), call.readFloat(record + segment::kLeftRoom),   call.readFloat(record + segment::kRightRoom),
                          call.readFloat(record + segment::kAngle),      call.readFloat(record + segment::kLength),     call.readFloat(record + segment::kTaper)};
    const std::uint32_t row = lanes + static_cast<std::uint32_t>(i) * lane::kStride;
    const std::uint32_t shift = row + lane::kShift;
    course.lanes[i] = {{static_cast<std::int16_t>(call.readU16(shift)), static_cast<std::int16_t>(call.readU16(shift + 2)), static_cast<std::int16_t>(call.readU16(shift + 4))},
                       call.readFloat(row + lane::kAngle),  call.readFloat(row + lane::kBase), call.readFloat(row + lane::kFactor),
                       call.readFloat(row + lane::kCenter), call.readFloat(row + lane::kLeft), call.readFloat(row + lane::kRight)};
    course.flags[i] = call.readU32(flags + static_cast<std::uint32_t>(i) * 4);
  }
}

// The particles' tables: the tint rows (three values of a row of four words), the spots of the body, the class rows (four selectors, then a float) and the
// floats of the data section.
inline void loadParticleTables(Call& call, sim::ParticleTables& tables) {
  using namespace particle_memory;
  for (std::uint32_t kind = 0; kind < tables.tints.size(); ++kind)
    for (std::uint32_t i = 0; i < 3; ++i) tables.tints[kind][i] = call.readS32(kTintTable + kind * 16 + i * 4);
  for (std::uint32_t i = 0; i < tables.spots.size(); ++i) tables.spots[i] = call.readVec4(kSpotTable + i * 16);
  for (std::uint32_t c = 0; c < tables.classes.size(); ++c) {
    const std::uint32_t row = kClassTable + c * kClassStride;
    for (std::uint32_t i = 0; i < 4; ++i) tables.classes[c].selectors[i] = call.readS32(row + 4 * i);
    tables.classes[c].dumpValue = dumpClassValue(call, static_cast<std::int32_t>(c));
  }
  const std::uint32_t gp = call.globalPointer();
  tables.wheelScatter = call.readFloat(gp - 0x7B70);
  tables.bodySizeScale = call.readFloat(gp - 0x7B6C);
  tables.bodyDepthScale = call.readFloat(gp - 0x7B68);
  tables.ageing = {call.readFloat(gp - 0x7B80), call.readFloat(gp - 0x7B7C), call.readFloat(gp - 0x7B78), call.readFloat(gp - 0x7B74)};
}

inline void loadConstants(Call& call, sim::GameConstants& constants) {
  using namespace data_layout;
  constants.positionScale = globals::positionScale(call);
  constants.contact = globals::contactConstants(call);
  constants.roadAlignment = globals::roadAlignmentConstants(call);
  constants.excursionMark = globals::excursionMarkSetup(call);
  constants.search = globals::searchConstants(call);
  constants.road = globals::roadConstants(call);
  constants.cornering = globals::corneringConstants(call);
  constants.lateralPush = globals::lateralPushConstants(call);
  constants.track = globals::trackConstants(call);
  constants.detour = globals::detourConstants(call);
  constants.timeStep = globals::timeStep(call);
  constants.rules = {call.readFloat(call.globalPointer() - 0x590C)};
  constants.carDrawDivisor = call.readFloat(call.globalPointer() - globals::kRandomFractionDivisorFromGp);
  constants.streamDrawDivisor = call.readFloat(call.globalPointer() - random_memory::kFractionDivisor);
  constants.bodyStep = globals::bodyStepConstants(call);
  constants.orientation = globals::orientationLimits(call);
  constants.frameQuadScale = frameWorld(call).quadScale;
  constants.edgeDamping = globals::edgeDamping(call);
  constants.wheelsGround = globals::wheelsGroundConstants(call);
  constants.wheelSpin = globals::wheelSpinConstants(call);
  constants.wheelAim = globals::wheelAimConstants(call);
  constants.shadowFrame = globals::shadowFrameConstants(call);
  constants.steeringAngle = globals::steeringAngleConstants(call);
  for (std::size_t i = 0; i < constants.classUnits.size(); ++i) constants.classUnits[i] = globals::classUnit(call, static_cast<std::uint32_t>(i));
  constants.avoid = globals::avoidGlobals(call);
  constants.chase = globals::chaseConstants(call);
  constants.approach = globals::approachConstants(call);
  constants.pulseTarget = globals::pulseTargetSetup(call);
  constants.bodyForces = globals::bodyForcesConstants(call);
  for (std::size_t i = 0; i < constants.surfaceKinds.size(); ++i) constants.surfaceKinds[i] = call.readFloat(globals::kKindTable + 4 * static_cast<std::uint32_t>(i));
  constants.sparkTrigger = globals::sparkTriggerConstants(call);
  constants.playerFlags = globals::playerFlagsSetup(call);
  loadParticleTables(call, constants.particles);
  constants.wheelParticleFloors = globals::wheelParticleFloors(call);
  constants.dumpTimer = globals::dumpTimerConstants(call);
  constants.excursion = globals::excursionConstants(call);
  constants.lanePlan = globals::lanePlanGlobals(call);
  constants.driverInput = globals::driverInputConstants(call);
  constants.follow = globals::followAimConstants(call);
  constants.drivetrain = globals::drivetrainConstants(call);
  constants.playerSound = globals::playerSoundConstants(call);
  constants.playerStep = {globals::forceLimitScale(call), globals::padVibrationTuning(call), globals::rumbleLimits(call),
                          call.readFloat(call.globalPointer() - globals::kSidewaysScaleFromGp), globals::steeringRateConstants(call), call.readFloat(globals::kLocateCeiling), globals::cellConstants(call)};
  constants.locate = globals::locateWorld(call).constants;
  for (std::size_t i = 0; i < constants.statusCeilings.size(); ++i) constants.statusCeilings[i] = call.readFloat(globals::kStatusCeilingTable + 4 * static_cast<std::uint32_t>(i));
}

// The sound's tables (sim_data.h `SoundData`). The table of sounds has as many records as fit before the table of ranges (assumed).
inline void loadSoundData(Call& call, sim::SoundData& sound) {
  using namespace sound_memory;
  static_assert((kRanges - kSoundEntries) / kSoundEntryStride == sim::kSoundEntryCount, "the table of sounds ends at the table of ranges");
  sound.enabled = true;
  sound.entries.clear();
  for (std::uint32_t i = 0; i < sim::kSoundEntryCount; ++i)
    sound.entries.push_back(readRecord<sim::SoundEntry>(call, soundEntryAddress(sim::kSoundTableFirstId + static_cast<std::int32_t>(i)), kSoundEntryMap));
  for (std::uint32_t i = 0; i < sound.pan.size(); ++i) sound.pan[i] = call.readU16(kPanTable + 2 * i);
  sound.streams.clear();
  for (std::uint32_t i = 0; i < 41; ++i) sound.streams.push_back({call.readS32(kStreamTable + 16 * i), call.readS32(kStreamTable + 16 * i + 4)});
  for (std::uint32_t d = 0; d < sim::kSoundRangeDirections; ++d)
    for (std::uint32_t r = 0; r < sim::kSoundRangeSelectors; ++r) {
      const std::uint32_t at = kRanges + d * kRangeDirectionStride + r * kRangeStride;
      sound.ranges[d * sim::kSoundRangeSelectors + r] = {call.readS32(at), call.readS32(at + 4)};
    }
}

// The pad driver's tables (sim/pad_data.h): the tables of ranges and the vibration patterns, at the addresses src/load/pad_data_load.cpp reads.
inline void loadPadTables(Call& call, sim::PadData& pad) {
  for (std::uint32_t i = 0; i < pad.pressure.size(); ++i) pad.pressure[i] = {call.readS32(0x2E27C8 + 8 * i), call.readS32(0x2E27C8 + 8 * i + 4)};
  for (std::uint32_t i = 0; i < pad.steering.size(); ++i) pad.steering[i] = {call.readS32(0x2E27E0 + 8 * i), call.readS32(0x2E27E0 + 8 * i + 4)};
  for (std::uint32_t i = 0; i < pad.wheelUpper.size(); ++i) pad.wheelUpper[i] = call.readS32(0x2E27F8 + 4 * i);
  for (std::uint32_t i = 0; i < pad.wheelLower.size(); ++i) pad.wheelLower[i] = call.readS32(0x2E2810 + 4 * i);
  for (std::uint32_t mode = 0; mode < pad.vibration.size(); ++mode) {
    pad.vibration[mode].clear();
    for (std::uint32_t at = call.readU32(0x2E2688 + 4 * mode);; at += 4) {
      pad.vibration[mode].push_back({static_cast<std::int8_t>(call.readU8(at)), static_cast<std::int8_t>(call.readU8(at + 1)), static_cast<std::int16_t>(call.readU16(at + 2))});
      if (pad.vibration[mode].back().duration < 0) break;
    }
  }
}

inline void loadTables(Call& call, sim::SimData& data) {
  using namespace data_layout;
  loadCourse(call, data.course);
  data.atanTable.resize(kAtanEntries);
  for (std::uint32_t i = 0; i < kAtanEntries; ++i) data.atanTable[i] = call.readFloat(kAtanTable + 4 * i);
  loadConstants(call, data.constants);
  loadSoundData(call, data.sound);
  loadPadTables(call, data.pad);
}

}  // namespace kamata::v1
