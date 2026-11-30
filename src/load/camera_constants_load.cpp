#include "load/camera_constants_load.h"

#include <cstddef>
#include <utility>

namespace kamata::load {
namespace {

constexpr std::uint32_t kDriverDrop = 0x332698, kLookBackDrop = 0x33269C, kFocal = 0x332694, kTwoPlayerFocal = 0x332690;
constexpr std::uint32_t kLookBackHigh = 0x3326A0, kLookBackHighBy = 0x3326A4, kLookBackLow = 0x3326A8, kLookBackLowBy = 0x3326AC;
constexpr std::uint32_t kFarDistance = 0x3326B0, kProjectionYScale = 0x332688;
// The flyover camera's words, at gp (0x33A670) less 0x7408, 0x7404, 0x740C and 0x73FC.
constexpr std::uint32_t kLaneScaleNegative = 0x333268, kLaneScalePositive = 0x33326C, kNodeSearchScale = 0x333264, kNearRatio = 0x333274;
// The depth of field's, at gp less 0x7418, 0x741C, 0x73F8 and 0x7428.
constexpr std::uint32_t kDofDistanceScale = 0x333258, kDofFocalScale = 0x333254, kDofNearRatio = 0x333278, kDofFar = 0x333248;
// The demo camera's, at gp less 0x7414 and 0x7410.
constexpr std::uint32_t kDemoDefaultSpan = 0x33325C, kDemoTickScale = 0x333260;
// The shake's, at gp less 0x73F4 and 0x73F0.
constexpr std::uint32_t kShakeRandomScale = 0x33327C, kShakeDistanceScale = 0x333280;
// The race camera's modes 1 to 3 (`RaceCameraConstants`): the block 0x3326B4 .. 0x332768 (46 floats, `sim::readRaceCameraBlock` maps them to the members), and mode 2's height word at load.
constexpr std::uint32_t kRaceCameraBlock = 0x3326B4, kAboveHeightAtLoad = 0x333B04;
// The replay's free view 2's words (`FreeCarConstants`), 0x33276C + 4 * index, in the structure's order. The word 0x3327DC (index 28) is read by nothing and is not loaded.
constexpr std::uint32_t kFreeCarFar = 0x33276C, kFreeCarDigitalRise = 0x332770, kFreeCarDigitalFall = 0x332774, kFreeCarDigitalUpper = 0x332778, kFreeCarDigitalUpperBy = 0x33277C;
constexpr std::uint32_t kFreeCarWheelRate = 0x332780, kFreeCarWheelUpperBy = 0x332784, kFreeCarWheelLower = 0x332788, kFreeCarWheelLowerBy = 0x33278C;
constexpr std::uint32_t kFreeCarStickRise = 0x332790, kFreeCarStickFall = 0x332794, kFreeCarStickUpper = 0x332798, kFreeCarStickUpperBy = 0x33279C;
constexpr std::uint32_t kFreeCarLower = 0x3327A0, kFreeCarLowerBy = 0x3327A4;
constexpr std::uint32_t kFreeCarAxisRate = 0x3327A8, kFreeCarAxisUpperBy = 0x3327AC, kFreeCarAxisLower = 0x3327B0, kFreeCarAxisLowerBy = 0x3327B4;
constexpr std::uint32_t kFreeCarCapUpper = 0x3327B8, kFreeCarCapUpperBy = 0x3327BC, kFreeCarCapLower = 0x3327C0, kFreeCarCapLowerBy = 0x3327C4, kFreeCarAxisDivisor = 0x3327C8;
constexpr std::uint32_t kFreeCarAngleUpper = 0x3327CC, kFreeCarAngleUpperBy = 0x3327D0, kFreeCarAngleLower = 0x3327D4, kFreeCarAngleLowerBy = 0x3327D8;
// The replay's free view 3's words (`FreeTrackConstants`): the block 0x332DEC .. 0x332EC0 (54 floats, `sim::readFreeTrackBlock` maps them to the members), the quad lane scale and the drift step's word.
constexpr std::uint32_t kFreeTrackBlock = 0x332DEC, kFreeTrackQuadLaneScale = 0x333270, kFreeTrackDriftStepAtLoad = 0x333B60;

}  // namespace

core::Outcome<sim::CameraConstants> loadCameraConstants(const assets::ExecutableImage& image) {
  assets::ImageReader reader(image);
  sim::CameraConstants c;
  c.focal = reader.f32(kFocal);
  c.twoPlayerFocal = reader.f32(kTwoPlayerFocal);
  c.driverDrop = reader.f32(kDriverDrop);
  c.lookBackDrop = reader.f32(kLookBackDrop);
  c.lookBackWrap = {reader.f32(kLookBackHigh), reader.f32(kLookBackHighBy), reader.f32(kLookBackLow), reader.f32(kLookBackLowBy)};
  c.projectionYScale = reader.f32(kProjectionYScale);
  c.farDistance = reader.f32(kFarDistance);
  c.laneScaleNegative = reader.f32(kLaneScaleNegative);
  c.laneScalePositive = reader.f32(kLaneScalePositive);
  c.nodeSearchScale = reader.f32(kNodeSearchScale);
  c.nearRatio = reader.f32(kNearRatio);
  c.dofDistanceScale = reader.f32(kDofDistanceScale);
  c.dofFocalScale = reader.f32(kDofFocalScale);
  c.dofNearRatio = reader.f32(kDofNearRatio);
  c.dofFar = reader.f32(kDofFar);
  c.demoDefaultSpan = reader.f32(kDemoDefaultSpan);
  c.demoTickScale = reader.f32(kDemoTickScale);
  c.shakeRandomScale = reader.f32(kShakeRandomScale);
  c.shakeDistanceScale = reader.f32(kShakeDistanceScale);
  sim::readRaceCameraBlock(c.modes, [&reader](std::size_t index) { return reader.f32(kRaceCameraBlock + 4 * static_cast<std::uint32_t>(index)); });
  c.modes.aboveHeightAtLoad = reader.f32(kAboveHeightAtLoad);
  sim::FreeCarConstants& free = c.freeCar;
  free.farDistance = reader.f32(kFreeCarFar);
  free.digitalRise = reader.f32(kFreeCarDigitalRise);
  free.digitalFall = reader.f32(kFreeCarDigitalFall);
  free.digitalUpper = reader.f32(kFreeCarDigitalUpper);
  free.digitalUpperBy = reader.f32(kFreeCarDigitalUpperBy);
  free.wheelRate = reader.f32(kFreeCarWheelRate);
  free.wheelUpperBy = reader.f32(kFreeCarWheelUpperBy);
  free.wheelLower = reader.f32(kFreeCarWheelLower);
  free.wheelLowerBy = reader.f32(kFreeCarWheelLowerBy);
  free.stickRise = reader.f32(kFreeCarStickRise);
  free.stickFall = reader.f32(kFreeCarStickFall);
  free.stickUpper = reader.f32(kFreeCarStickUpper);
  free.stickUpperBy = reader.f32(kFreeCarStickUpperBy);
  free.lower = reader.f32(kFreeCarLower);
  free.lowerBy = reader.f32(kFreeCarLowerBy);
  free.axisRate = reader.f32(kFreeCarAxisRate);
  free.axisUpperBy = reader.f32(kFreeCarAxisUpperBy);
  free.axisLower = reader.f32(kFreeCarAxisLower);
  free.axisLowerBy = reader.f32(kFreeCarAxisLowerBy);
  free.capUpper = reader.f32(kFreeCarCapUpper);
  free.capUpperBy = reader.f32(kFreeCarCapUpperBy);
  free.capLower = reader.f32(kFreeCarCapLower);
  free.capLowerBy = reader.f32(kFreeCarCapLowerBy);
  free.axisDivisor = reader.f32(kFreeCarAxisDivisor);
  free.angleUpper = reader.f32(kFreeCarAngleUpper);
  free.angleUpperBy = reader.f32(kFreeCarAngleUpperBy);
  free.angleLower = reader.f32(kFreeCarAngleLower);
  free.angleLowerBy = reader.f32(kFreeCarAngleLowerBy);
  sim::readFreeTrackBlock(c.freeTrack, [&reader](std::size_t index) { return reader.f32(kFreeTrackBlock + 4 * static_cast<std::uint32_t>(index)); });
  c.freeTrack.quadLaneScale = reader.f32(kFreeTrackQuadLaneScale);
  c.freeTrack.driftStepAtLoad = reader.f32(kFreeTrackDriftStepAtLoad);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::CameraConstants>::failure(status.error);
  return core::Outcome<sim::CameraConstants>::success(std::move(c));
}

}  // namespace kamata::load
