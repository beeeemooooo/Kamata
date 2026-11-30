#pragma once
// Where the race camera's words are in the original's memory, and the two directions between that memory and the camera's records (docs/behaviour/view.md 9). Test code
// only: `src` knows none of these addresses. The memory is anything with `read32` and `write32` of a guest address (the V0's `GuestMem`, the lockstep's image of the
// oracle's RAM), so the one mapping serves both. Every address is observed in the generated functions' listings (the comments name the function that uses it).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "sim/camera_constants.h"
#include "sim/free_view_pad.h"
#include "sim/free_view_track.h"
#include "sim/camera_stage.h"
#include "sim/intro_camera.h"
#include "sim/camera_state.h"
#include "sim/demo_camera_state.h"
#include "sim/demo_camera_step.h"
#include "sim/demo_path.h"
#include "sim/free_view_car.h"
#include "sim/player_second_record.h"
#include "sim/race_mode_rules.h"

namespace kamata::v4::camera_memory {

// The game's global pointer: gp - 0x5918 is the pad step's extra bytes (two a player), gp - 0x5910 the word 16.0 (0x2001B8 reads it).
inline constexpr std::uint32_t kGlobalPointer = 0x33A670;
inline constexpr std::uint32_t kPadExtras = kGlobalPointer - 0x5918;
inline constexpr std::uint32_t kPositionScale = kGlobalPointer - 0x5910;

// The data words of the camera (0x2001B8, 0x200338, 0x200518).
inline constexpr std::uint32_t kFocalConstant = 0x332694, kDriverDropConstant = 0x332698, kLookBackDropConstant = 0x33269C;
inline constexpr std::uint32_t kLookBackWrapHigh = 0x3326A0, kLookBackWrapHighBy = 0x3326A4, kLookBackWrapLow = 0x3326A8, kLookBackWrapLowBy = 0x3326AC;
inline constexpr std::uint32_t kFarConstant = 0x3326B0, kProjectionYScaleConstant = 0x332688;
inline constexpr std::uint32_t kLaneScaleNegative = 0x333268, kLaneScalePositive = 0x33326C, kNodeSearchScale = 0x333264, kNearRatio = 0x333274;   // the flyover camera's words (gp less 0x7408, 0x7404, 0x740C, 0x73FC)

// The camera block and the race words it keeps (0x200518, 0x200E28, 0x220E10, 0x2169E0).
inline constexpr std::uint32_t kProjectionYScaleBlock = 0x1DE0CB8;
inline constexpr std::uint32_t kFocal = 0x1DE0CB0, kNear = 0x1DE0CCC, kFar = 0x1DE0CD0, kWorldToView = 0x1DE0CE0, kAngles = 0x1DE0E10, kEye = 0x1DE0E20;
// (the four words are arrays by view, 4 bytes apart; the camera block below them is one, and the second view of the two-player race overwrites it: the trace's block is view 1's, docs/behaviour/view.md 10)
inline constexpr std::uint32_t kMode = 0x1DC0B14, kViewChanged = 0x1DC0B1C, kLookingBack = 0x1DC0B24, kLookBackPose = 0x1DC0B2C, kViewCount = 0x1DC0B68, kViewStride = 4;
inline constexpr std::uint32_t kListener = 0x1E37360, kListenerPosition = 0x1E37370, kListenerDirection = 0x1E37390, kListenerVelocity = 0x1E373A0, kListenerNode = 0x1E373B4;

// The hub, the world and the car the view follows.
inline constexpr std::uint32_t kRaceMode = 0x1DBFCE0, kAllCars = 0x1DBFD54, kPlayerCount = 0x1DBFD8C, kGameMode = 0x1DC0140, kSilence = 0x1DC0BD8;
inline constexpr std::uint32_t kCarPosition = 0x10, kCarAngles = 0x20, kCarFootprintFront = 0x58, kCarFootprintRear = 0x78, kCarVelocity = 0xD0, kCarNode = 0x1BC, kCarLateral = 0x1CC;

// The race camera's modes 1 to 3 (0x200518): the pause words that freeze the chase camera, the work record's pointer (the segment-frame record is at +0x880 of what it points at, the search record at +0xB50), the
// chase filter (0x10 a view), mode 2's height word and the data block of the modes (`sim::RaceCameraConstants`).
inline constexpr std::uint32_t kPadsHeld = 0x1DC0150, kPausedTicks = 0x1DC0158, kWorkPointer = 0x334D48, kFrameInWorkRecord = 0x880, kSearchInWorkRecord = 0xB50;
inline constexpr std::uint32_t kChaseFilter = 0x1DBFBC0, kChaseFilterStride = 0x10, kAboveHeight = 0x333B04, kRaceCameraBlock = 0x3326B4;
inline constexpr std::uint32_t kFrameQuadScaleFromGp = 0x7B40, kSearchScaleFromGp = 0x7B00, kSearchThresholdFromGp = 0x7AFC;

template <class Memory>
float readFloat(const Memory& memory, std::uint32_t address) {
  const std::uint32_t bits = memory.read32(address);
  float value;
  std::memcpy(&value, &bits, sizeof value);
  return value;
}

template <class Memory>
void writeFloat(Memory& memory, std::uint32_t address, float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  memory.write32(address, bits);
}

template <class Memory>
core::Vec4 readVec4(const Memory& memory, std::uint32_t address) {
  return {readFloat(memory, address), readFloat(memory, address + 4), readFloat(memory, address + 8), readFloat(memory, address + 12)};
}

template <class Memory>
void writeVec4(Memory& memory, std::uint32_t address, const core::Vec4& v) {
  writeFloat(memory, address, v.x);
  writeFloat(memory, address + 4, v.y);
  writeFloat(memory, address + 8, v.z);
  writeFloat(memory, address + 12, v.w);
}

template <class Memory>
core::Mat4 readMat4(const Memory& memory, std::uint32_t address) {
  return {{readVec4(memory, address), readVec4(memory, address + 16), readVec4(memory, address + 32), readVec4(memory, address + 48)}};
}

template <class Memory>
void writeMat4(Memory& memory, std::uint32_t address, const core::Mat4& m) {
  for (std::uint32_t row = 0; row < 4; ++row) writeVec4(memory, address + 16 * row, m.row[row]);
}

// The replay's free view 2 (0x200F60, 0x201028): its 29 data words, the filter words, the clock words and the pad words of player 0 it reads.
inline constexpr std::uint32_t kFreeCarWords = 0x33276C;
inline constexpr std::uint32_t kFreeCarSlot = 0x1DBFCA0, kFreeCarCounter = 0x1DBFCA8, kFreeCarCap = 0x1DBFCB0, kFreeCarAngle = 0x1DBFCB4, kFreeCarSpare = 0x1DBFCB8;
inline constexpr std::uint32_t kFrameWord = 0x334DE0, kTimeStep = 0x334D64, kPadScheme = 0x368394, kPadHeld = 0x36839C, kPadAnalog = 0x3683A8, kPadWheel = 0x3683F6, kPadAxis = 0x3683FE, kPadSetup = 0x1DBFB38;

// The replay's free view 3 (0x21EFA8): its data block (54 words), the quad lane scale, the state words and the drift step's word, and the car words it reads beyond the camera's.
inline constexpr std::uint32_t kFreeTrackBlock = 0x332DEC, kFreeTrackQuadLaneScale = 0x333270, kFreeTrackDrift = 0x334A94, kFreeTrackDriftStep = 0x333B60;
inline constexpr std::uint32_t kCarWheelFrontZ = 0x98, kCarWheelRearZ = 0xB8;

template <class Memory>
sim::CameraConstants readConstants(const Memory& memory) {
  sim::CameraConstants c;
  c.focal = readFloat(memory, kFocalConstant);
  c.driverDrop = readFloat(memory, kDriverDropConstant);
  c.lookBackDrop = readFloat(memory, kLookBackDropConstant);
  c.lookBackWrap = {readFloat(memory, kLookBackWrapHigh), readFloat(memory, kLookBackWrapHighBy), readFloat(memory, kLookBackWrapLow), readFloat(memory, kLookBackWrapLowBy)};
  c.projectionYScale = readFloat(memory, kProjectionYScaleConstant);
  c.farDistance = readFloat(memory, kFarConstant);
  c.laneScaleNegative = readFloat(memory, kLaneScaleNegative);
  c.laneScalePositive = readFloat(memory, kLaneScalePositive);
  c.nodeSearchScale = readFloat(memory, kNodeSearchScale);
  c.nearRatio = readFloat(memory, kNearRatio);
  // the modes 1 to 3's block 0x3326B4 + 4 * index through the one mapping, then mode 2's height word
  sim::readRaceCameraBlock(c.modes, [&memory](std::size_t index) { return readFloat(memory, kRaceCameraBlock + 4 * static_cast<std::uint32_t>(index)); });
  c.modes.aboveHeightAtLoad = readFloat(memory, kAboveHeight);
  // the free view 2's words, by their own addresses 0x33276C + 4 * index (the word 28, 0x3327DC, is read by nothing)
  const auto word = [&memory](std::uint32_t index) { return readFloat(memory, kFreeCarWords + 4 * index); };
  sim::FreeCarConstants& f = c.freeCar;
  f.farDistance = word(0);
  f.digitalRise = word(1);
  f.digitalFall = word(2);
  f.digitalUpper = word(3);
  f.digitalUpperBy = word(4);
  f.wheelRate = word(5);
  f.wheelUpperBy = word(6);
  f.wheelLower = word(7);
  f.wheelLowerBy = word(8);
  f.stickRise = word(9);
  f.stickFall = word(10);
  f.stickUpper = word(11);
  f.stickUpperBy = word(12);
  f.lower = word(13);
  f.lowerBy = word(14);
  f.axisRate = word(15);
  f.axisUpperBy = word(16);
  f.axisLower = word(17);
  f.axisLowerBy = word(18);
  f.capUpper = word(19);
  f.capUpperBy = word(20);
  f.capLower = word(21);
  f.capLowerBy = word(22);
  f.axisDivisor = word(23);
  f.angleUpper = word(24);
  f.angleUpperBy = word(25);
  f.angleLower = word(26);
  f.angleLowerBy = word(27);
  // the free view 3's words (0x21EFA8): the block 0x332DEC + 4 * index through the one mapping, then the two single words
  sim::FreeTrackConstants& t = c.freeTrack;
  sim::readFreeTrackBlock(t, [&memory](std::size_t index) { return readFloat(memory, kFreeTrackBlock + 4 * static_cast<std::uint32_t>(index)); });
  t.quadLaneScale = readFloat(memory, kFreeTrackQuadLaneScale);
  t.driftStepAtLoad = readFloat(memory, kFreeTrackDriftStep);
  return c;
}

// The walk to the car's segment's constants (0x20AFB0: gp - 0x7B48 the scale, gp - 0x7B44 the threshold).
template <class Memory>
sim::LocateConstants readLocateConstants(const Memory& memory) {
  return {readFloat(memory, kGlobalPointer - 0x7B48), readFloat(memory, kGlobalPointer - 0x7B44)};
}

// The free view 3's state words (0x21EFA8): the drift, the heading, the idle counter, the distance and the drift step. A state read from memory has its drift step.
template <class Memory>
sim::FreeViewTrackState readFreeTrackState(const Memory& memory) {
  sim::FreeViewTrackState s;
  s.drift = readFloat(memory, kFreeTrackDrift);
  s.heading = readFloat(memory, kFreeTrackDrift + 4);
  s.idle = static_cast<std::int32_t>(memory.read32(kFreeTrackDrift + 8));
  s.distance = readFloat(memory, kFreeTrackDrift + 12);
  s.driftStep = readFloat(memory, kFreeTrackDriftStep);
  return s;
}

template <class Memory>
void writeFreeTrackState(Memory& memory, const sim::FreeViewTrackState& s) {
  writeFloat(memory, kFreeTrackDrift, s.drift);
  writeFloat(memory, kFreeTrackDrift + 4, s.heading);
  memory.write32(kFreeTrackDrift + 8, static_cast<std::uint32_t>(s.idle));
  writeFloat(memory, kFreeTrackDrift + 12, s.distance);
  writeFloat(memory, kFreeTrackDriftStep, s.driftStep);
}

// The camera's state as the original keeps it at the end of a tick. The look-back word is the game's float, 0.0 or 1.0: "held" is any other value, as the original's
// `== 0.0` test reads it. The cut counter is ours and lives in no word.
template <class Memory>
sim::CameraState readState(const Memory& memory, std::uint32_t view = 0) {
  sim::CameraState s;
  s.mode = static_cast<std::int32_t>(memory.read32(kMode + kViewStride * view));
  s.viewChanged = memory.read32(kViewChanged + kViewStride * view) != 0;
  s.lookingBack = readFloat(memory, kLookingBack + kViewStride * view) != 0.0f;
  s.lookBackPose = memory.read32(kLookBackPose + kViewStride * view) != 0;
  s.focal = readFloat(memory, kFocal);
  s.nearDistance = readFloat(memory, kNear);
  s.farDistance = readFloat(memory, kFar);
  s.angles = readVec4(memory, kAngles);
  s.eye = readVec4(memory, kEye);
  s.worldToView = readMat4(memory, kWorldToView);
  constexpr std::uint32_t kRecordStride = 0x70;   // the listener's records: one a player
  s.listener.position = readVec4(memory, kListenerPosition + kRecordStride * view);
  s.listener.direction = readVec4(memory, kListenerDirection + kRecordStride * view);
  s.listener.velocity = readVec4(memory, kListenerVelocity + kRecordStride * view);
  return s;
}

// The listener's flag of a player and the node of player 0 (the record of player 1 has its node outside the traced ranges), as the state's second record holds them (D447).
template <class Memory>
sim::PlayerSecondRecord readListenerSpot(const Memory& memory, std::uint32_t player) {
  constexpr std::uint32_t kRecordStride = 0x70;
  sim::PlayerSecondRecord record{};
  const std::uint32_t flag = kListener + kRecordStride * player;
  record.listenerSet = static_cast<std::uint8_t>(memory.read32(flag & ~3u) >> (8 * (flag & 3u)));
  if (player == 0) record.listenerNode = static_cast<std::uint16_t>(memory.read32(kListenerNode & ~3u) >> (8 * (kListenerNode & 3u)));
  return record;
}

// The flyover's clock words and the car its keyframes can be relative to (0x241158's reads): the counter at the end of the tick is the next tick's pose counter. `kIntroClock` is 0x1D691B0 (counter, then skip) and
// `kIntroNode` the node the camera function keeps (0x1D691B8).
inline constexpr std::uint32_t kIntroClock = 0x1D691B0, kIntroNode = 0x1D691B8;
inline constexpr std::uint32_t kCarMatrix = 0x3E0, kCarFraction = 0x1D0;
// What the flyover's shake (0x242C88) reads and writes outside the camera block: the C library's record (a pointer at 0x3182CC; the `rand` state at +0x58 of it) and the smoothed pair at gp - 0x6A44 and
// gp - 0x6A40. A trace holds them only when it was made with them in its ranges (`k6_mode_runs.py run shake`); the others read zero there.
inline constexpr std::uint32_t kLibraryRecordPointer = 0x3182CC, kLibraryStateOffset = 0x58, kShakePair = kGlobalPointer - 0x6A44;

template <class Memory>
sim::IntroCar readIntroCar(const Memory& memory, std::uint32_t car) {
  sim::IntroCar in;
  in.position = readVec4(memory, car);
  in.matrix = readMat4(memory, car + kCarMatrix);
  in.node = static_cast<std::int32_t>(memory.read32(car + kCarNode));
  in.fraction = readFloat(memory, car + kCarFraction);
  return in;
}

// The car of the view at `car`, the pad's two bytes of player 0 and the race's words, as 0x2123E8 and 0x200E28 read them.
template <class Memory>
sim::CameraInput readInput(const Memory& memory, std::uint32_t car, std::uint32_t view = 0) {
  sim::CameraInput in;
  in.view = static_cast<std::int32_t>(view);
  in.gameMode = static_cast<std::int32_t>(memory.read32(kGameMode));
  in.raceMode = sim::checkedRaceMode(static_cast<std::int32_t>(memory.read32(kRaceMode)));
  in.playerCount = static_cast<std::int32_t>(memory.read32(kPlayerCount));
  in.silent = memory.read32(kSilence) != 0;
  in.positionScale = readFloat(memory, kPositionScale);
  in.car.bodyPosition = readVec4(memory, car);
  in.car.carPosition = readVec4(memory, car + kCarPosition);
  in.car.angles = readVec4(memory, car + kCarAngles);
  in.car.velocity = readVec4(memory, car + kCarVelocity);
  in.car.footprintFront = readFloat(memory, car + kCarFootprintFront);
  in.car.footprintRear = readFloat(memory, car + kCarFootprintRear);
  in.car.node = memory.read32(car + kCarNode);
  in.car.lateral = readFloat(memory, car + kCarLateral);
  const std::uint32_t extras = memory.read32(kPadExtras) >> (16 * view);   // two bytes a player (gp - 0x5918 + 2 p)
  in.pad.changeView = (extras & 0xFFu) != 0;
  in.pad.lookBack = ((extras >> 8) & 0xFFu) != 0;
  in.pad.held = static_cast<std::uint16_t>(memory.read32(kPadHeld & ~3u) >> (8 * (kPadHeld & 3u)));   // 0x36839C: the halfword at the (word-aligned) address
  in.padsHeld = memory.read32(kPadsHeld);
  in.pausedTicks = static_cast<std::int32_t>(memory.read32(kPausedTicks));
  return in;
}

// The segment-frame record 0x20B4F8 makes (src/sim/segment_frame_record.h), at `base` (the work record + 0x880): the offsets are the field map of tests/v1/thunks/frame_map.h.
template <class Memory>
sim::SegmentFrameRecord readFrameRecord(const Memory& memory, std::uint32_t base) {
  sim::SegmentFrameRecord r{};
  r.position = readVec4(memory, base + 0x00);
  r.depthForward = readFloat(memory, base + 0x20);
  r.depthBackward = readFloat(memory, base + 0x24);
  r.segment = static_cast<std::int32_t>(memory.read32(base + 0x28));
  r.key = readFloat(memory, base + 0x2C);
  r.segmentFound = static_cast<std::int32_t>(memory.read32(base + 0x30));
  r.segmentNext = static_cast<std::int32_t>(memory.read32(base + 0x34));
  r.cornerFirst = static_cast<std::int32_t>(memory.read32(base + 0x38));
  r.cornerSecond = static_cast<std::int32_t>(memory.read32(base + 0x3C));
  r.point0 = readVec4(memory, base + 0x40);
  r.point1 = readVec4(memory, base + 0x50);
  r.point2 = readVec4(memory, base + 0x60);
  r.point3 = readVec4(memory, base + 0x70);
  r.startFirst = readVec4(memory, base + 0x80);
  r.startSecond = readVec4(memory, base + 0x90);
  r.widening = readVec4(memory, base + 0xA0);
  r.normalForward = readVec4(memory, base + 0xB0);
  r.normalBackward = readVec4(memory, base + 0xC0);
  r.firstEdge = readVec4(memory, base + 0xD0);
  r.secondEdge = readVec4(memory, base + 0xE0);
  r.lastCornerX = memory.read32(base + 0xF0);
  r.lastCornerY = memory.read32(base + 0xF4);
  r.lastCornerZ = memory.read32(base + 0xF8);
  r.fourthLane = memory.read32(base + 0xFC);
  r.anchor = readVec4(memory, base + 0x100);
  r.matrix = readMat4(memory, base + 0x110);
  return r;
}

template <class Memory>
void writeFrameRecord(Memory& memory, std::uint32_t base, const sim::SegmentFrameRecord& r) {
  writeVec4(memory, base + 0x00, r.position);
  writeFloat(memory, base + 0x20, r.depthForward);
  writeFloat(memory, base + 0x24, r.depthBackward);
  memory.write32(base + 0x28, static_cast<std::uint32_t>(r.segment));
  writeFloat(memory, base + 0x2C, r.key);
  memory.write32(base + 0x30, static_cast<std::uint32_t>(r.segmentFound));
  memory.write32(base + 0x34, static_cast<std::uint32_t>(r.segmentNext));
  memory.write32(base + 0x38, static_cast<std::uint32_t>(r.cornerFirst));
  memory.write32(base + 0x3C, static_cast<std::uint32_t>(r.cornerSecond));
  writeVec4(memory, base + 0x40, r.point0);
  writeVec4(memory, base + 0x50, r.point1);
  writeVec4(memory, base + 0x60, r.point2);
  writeVec4(memory, base + 0x70, r.point3);
  writeVec4(memory, base + 0x80, r.startFirst);
  writeVec4(memory, base + 0x90, r.startSecond);
  writeVec4(memory, base + 0xA0, r.widening);
  writeVec4(memory, base + 0xB0, r.normalForward);
  writeVec4(memory, base + 0xC0, r.normalBackward);
  writeVec4(memory, base + 0xD0, r.firstEdge);
  writeVec4(memory, base + 0xE0, r.secondEdge);
  memory.write32(base + 0xF0, r.lastCornerX);
  memory.write32(base + 0xF4, r.lastCornerY);
  memory.write32(base + 0xF8, r.lastCornerZ);
  memory.write32(base + 0xFC, r.fourthLane);
  writeVec4(memory, base + 0x100, r.anchor);
  writeMat4(memory, base + 0x110, r.matrix);
}

// The race camera's modes 1 to 3 (0x200518): the chase filter of a view (x, y, z, and the fourth word the vector add leaves) and mode 2's height word.
template <class Memory>
sim::RaceCameraModeState readModeState(const Memory& memory, std::uint32_t view = 0) {
  sim::RaceCameraModeState s;
  const std::uint32_t at = kChaseFilter + kChaseFilterStride * view;
  s.chase = {.x = readFloat(memory, at), .y = readFloat(memory, at + 4), .z = readFloat(memory, at + 8), .fourthLane = readFloat(memory, at + 12)};
  s.aboveHeight = readFloat(memory, kAboveHeight);
  return s;
}

template <class Memory>
void writeModeState(Memory& memory, const sim::RaceCameraModeState& s, std::uint32_t view = 0) {
  const std::uint32_t at = kChaseFilter + kChaseFilterStride * view;
  writeFloat(memory, at, s.chase.x);
  writeFloat(memory, at + 4, s.chase.y);
  writeFloat(memory, at + 8, s.chase.z);
  writeFloat(memory, at + 12, s.chase.fourthLane);
  writeFloat(memory, kAboveHeight, s.aboveHeight);
}

// The demo camera's block (0x2413D8; docs/behaviour/demo-camera.md): the camera block at 0x1D69160 (the sections' pointers, the records' tables, the two records, the view, the car, the timer, the mask and the
// node), the pad word of player 0, the sound driver's two bytes and the hub's car count.
inline constexpr std::uint32_t kDemoBlock = 0x1D69160, kDemoSectionPointers = 0x1D69160, kDemoRecordTables = 0x1D69170;   // four words each (sections 0 to 3)
inline constexpr std::uint32_t kDemoMode = 0x1D691C0, kDemoWrongWay = 0x1D691C4, kDemoRecords = 0x1D691C8, kDemoRecordStride = 0x14, kDemoCar = 0x1D691F0, kDemoTimer = 0x1D691F4, kDemoDisabled = 0x1D691F8, kDemoNode = 0x1D691BC;
inline constexpr std::uint32_t kDemoPad = 0x3683A0, kCutNotice = 0x1E373B9, kShotNotice = 0x1E373BA, kCarCount = 0x1DBFD14, kReverse = 0x1DBFCF0;
inline constexpr std::uint32_t kCarFacingAlong = 0x1E0, kCarMovingAlong = 0x1E4, kCarLap = 0x204;
inline constexpr std::uint32_t kDemoNextViewButton = 0x10, kDemoPreviousCarButton = 1, kDemoNextCarButton = 2;

template <class Memory>
std::uint8_t readByte(const Memory& memory, std::uint32_t address) {
  return static_cast<std::uint8_t>(memory.read32(address & ~3u) >> (8 * (address & 3u)));
}

// A record's entry pointer as (section, place): the section whose table holds it. Section 0 is the flyover's (not a demo section); a pointer in none gives section 0.
template <class Memory>
void readDemoEntry(const Memory& memory, std::uint32_t pointer, const sim::DemoPath& path, std::uint8_t& section, std::uint32_t& entry) {
  section = 0;
  entry = 0;
  for (std::uint32_t s = 1; s <= sim::kDemoSections; ++s) {
    const std::uint32_t table = memory.read32(kDemoRecordTables + 4 * s);
    const std::uint32_t bytes = 16 * static_cast<std::uint32_t>(path.sections[s - 1].size());
    if (table != 0 && pointer >= table && pointer - table < bytes) {
      section = static_cast<std::uint8_t>(s);
      entry = (pointer - table) / 16;
      return;
    }
  }
}

template <class Memory>
sim::DemoCameraState readDemoState(const Memory& memory, const sim::DemoPath& path) {
  sim::DemoCameraState s;
  s.mode = static_cast<std::int32_t>(memory.read32(kDemoMode));
  s.wrongWay = memory.read32(kDemoWrongWay) != 0;
  for (std::uint32_t i = 0; i < 2; ++i) {
    const std::uint32_t at = kDemoRecords + kDemoRecordStride * i;
    sim::DemoRecord& r = s.records[i];
    r.state = static_cast<std::int32_t>(memory.read32(at));
    r.picked = memory.read32(at + 4) != 0;
    r.counter = static_cast<std::int32_t>(memory.read32(at + 8));
    r.eased = readFloat(memory, at + 12);
    readDemoEntry(memory, memory.read32(at + 16), path, r.section, r.entry);
  }
  s.car = static_cast<std::int32_t>(memory.read32(kDemoCar));
  s.timer = static_cast<std::int32_t>(memory.read32(kDemoTimer));
  s.disabled = memory.read32(kDemoDisabled);
  s.node = static_cast<std::int32_t>(memory.read32(kDemoNode));
  s.freeTrack = readFreeTrackState(memory);
  s.cutNotice = readByte(memory, kCutNotice);
  s.shotNotice = readByte(memory, kShotNotice);
  return s;
}

// A race car as the demo camera reads it (the car record at `car`).
template <class Memory>
sim::DemoCar readDemoCar(const Memory& memory, std::uint32_t car) {
  sim::DemoCar d;
  const sim::IntroCar intro = readIntroCar(memory, car);
  d.view = readInput(memory, car).car;
  d.matrix = intro.matrix;
  d.node = intro.node;
  d.fraction = intro.fraction;
  d.lap = static_cast<std::int32_t>(memory.read32(car + kCarLap));
  d.movingAlong = static_cast<std::uint16_t>(memory.read32(car + kCarMovingAlong));
  d.facingAlong = static_cast<std::int32_t>(memory.read32(car + kCarFacingAlong));
  d.wheelFrontZ = readFloat(memory, car + kCarWheelFrontZ);
  d.wheelRearZ = readFloat(memory, car + kCarWheelRearZ);
  return d;
}

// A byte and a halfword at a guest address, as unsigned values (`readByte` above gives the byte as a `uint8_t`).
template <class Memory>
std::uint32_t readByteOf(const Memory& memory, std::uint32_t address) { return (memory.read32(address & ~3u) >> (8 * (address & 3u))) & 0xFFu; }
template <class Memory>
std::uint32_t readHalfOf(const Memory& memory, std::uint32_t address) { return (memory.read32(address & ~3u) >> (8 * (address & 3u))) & 0xFFFFu; }

// View 2's state words (0x1DBFCA0 ..) and its input for the car `car` (the record's address) in the list place `slot`.
template <class Memory>
sim::FreeViewCarState readFreeViewState(const Memory& memory) {
  sim::FreeViewCarState s;
  s.car = static_cast<std::int32_t>(memory.read32(kFreeCarSlot));
  s.counter = memory.read32(kFreeCarCounter);
  s.cap = readFloat(memory, kFreeCarCap);
  s.angle = readFloat(memory, kFreeCarAngle);
  s.spare[0] = readFloat(memory, kFreeCarSpare);
  s.spare[1] = readFloat(memory, kFreeCarSpare + 4);
  return s;
}

template <class Memory>
void writeFreeViewState(Memory& memory, const sim::FreeViewCarState& s) {
  memory.write32(kFreeCarSlot, static_cast<std::uint32_t>(s.car));
  memory.write32(kFreeCarCounter, s.counter);
  writeFloat(memory, kFreeCarCap, s.cap);
  writeFloat(memory, kFreeCarAngle, s.angle);
  writeFloat(memory, kFreeCarSpare, s.spare[0]);
  writeFloat(memory, kFreeCarSpare + 4, s.spare[1]);
}

template <class Memory>
sim::FreeViewPad readFreeViewPad(const Memory& memory) {
  sim::FreeViewPad pad;
  pad.scheme = memory.read32(kPadScheme);
  pad.reading.buttons = static_cast<std::uint16_t>(readHalfOf(memory, kPadHeld));
  for (std::uint32_t i = 0; i < sim::kPadAnalogBytes; ++i) pad.reading.analog[i] = static_cast<std::uint8_t>(readByteOf(memory, kPadAnalog + i));
  pad.reading.wheel = static_cast<std::int16_t>(readHalfOf(memory, kPadWheel));
  pad.centre = static_cast<std::uint8_t>(readByteOf(memory, kPadSetup));
  pad.lower = static_cast<std::uint8_t>(readByteOf(memory, kPadSetup + 2));
  pad.upper = static_cast<std::uint8_t>(readByteOf(memory, kPadSetup + 5));
  pad.axis = static_cast<std::int16_t>(readHalfOf(memory, kPadAxis));
  return pad;
}

template <class Memory>
sim::FreeViewCarInput readFreeViewInput(const Memory& memory, std::uint32_t car, std::int32_t slot) {
  sim::FreeViewCarInput in;
  in.camera = readInput(memory, car);
  in.carMatrix = readMat4(memory, car + kCarMatrix);
  in.carSlot = slot;
  in.frameWord = memory.read32(kFrameWord);
  in.timeStep = readFloat(memory, kTimeStep);
  in.pad = readFreeViewPad(memory);
  return in;
}


// The demo camera's pad: the pressed buttons of player 0.
template <class Memory>
sim::DemoPad readDemoPad(const Memory& memory) {
  const std::uint32_t word = memory.read32(kDemoPad);
  return {(word & kDemoNextViewButton) != 0, (word & kDemoPreviousCarButton) != 0, (word & kDemoNextCarButton) != 0, readFreeViewPad(memory)};
}

}  // namespace kamata::v4::camera_memory
