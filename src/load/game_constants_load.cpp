#include "load/game_constants_load.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace kamata::load {
namespace {

// The tables of the read-only data and the words of the data section that no offset from the global pointer reaches.
constexpr std::uint32_t kSurfaceKindTable = 0x2E22D0, kClassUnitTable = 0x2E22E0;
constexpr std::uint32_t kTintTable = 0x2E2330, kTintStride = 16, kTintWords = 3, kSpotTable = 0x2E2370, kSpotStride = 16, kClassRowTable = 0x2E2490, kClassRowStride = 0x14, kClassRowValue = 0x10;
constexpr std::uint32_t kOtherEdgeSide = 0x333B1C, kEdgeSide = 0x333B18, kLocateCeiling = 0x333B14, kStartingGap = 0x333B10;
constexpr std::uint32_t kApproachLead = 0x333B08, kApproachSoonest = 0x333B0C;

// The tables lie one after the other in the executable's data: the loader's counts must run each to the start of the next, or one table would be read into another.
constexpr std::uint32_t kBodySpotsEnd = 0x2E2490, kClassRowsEnd = 0x2E2600;   // the spots end where the class rows start; the rows end (zero rows after the game's 16) at the next table
static_assert(kClassUnitTable + 4 * sim::kClassUnits == kTintTable, "the class units' 20 floats run to the tints");
static_assert(kSpotTable + kSpotStride * sim::kParticleSpots == kBodySpotsEnd && kBodySpotsEnd == kClassRowTable, "the body's 18 spots run to the class rows");
static_assert(kClassRowTable + kClassRowStride * sim::kParticleClasses <= kClassRowsEnd, "the 18 class rows (the classes go to 17: k6-pacman's cars) stay inside the data the game holds before the next table");

// Reads floats of the data section: `below(n)` is the float at `gp - n`, the way the game's code addresses it.
class DataSection {
 public:
  DataSection(assets::ImageReader& reader, std::uint32_t globalPointer) : reader_(reader), gp_(globalPointer) {}

  float below(std::uint32_t n) { return reader_.f32(gp_ - n); }
  float at(std::uint32_t address) { return reader_.f32(address); }
  std::int32_t integerAt(std::uint32_t address) { return reader_.s32(address); }
  core::Vec4 vectorAt(std::uint32_t address) { return reader_.vec4(address); }
  sim::WrapBounds wrap(std::uint32_t first) { return {.high = below(first), .highBy = below(first - 4), .low = below(first - 8), .lowBy = below(first - 12)}; }

 private:
  assets::ImageReader& reader_;
  std::uint32_t gp_;
};

sim::ContactConstants contact(DataSection& d) {
  return {d.below(0x7B1C), d.below(0x7B18), d.below(0x7B14), d.at(kOtherEdgeSide), {d.below(0x7B24), d.below(0x7B20), d.at(kEdgeSide)}};
}

sim::RoadAlignmentConstants roadAlignment(DataSection& d) {
  return {.movingLimit = d.below(0x7D54), .angleOffset = d.below(0x7D50), .angleWrap = d.wrap(0x7D4C), .facingLimit = d.below(0x7D3C)};
}

sim::CorneringConstants cornering(DataSection& d) {
  return {d.below(0x7DF8), d.below(0x7DF4), d.below(0x7DF0), d.below(0x7DEC), d.below(0x7DE8), d.below(0x7DE4), d.below(0x7DE0)};
}

sim::LateralPushConstants lateralPush(DataSection& d) {
  return {d.below(0x7D10), d.below(0x7D0C), d.below(0x7D08), d.below(0x7D04), d.below(0x7D00), d.below(0x7CFC), d.below(0x7CF8), d.below(0x7CF4)};
}

sim::BodyForcesConstants bodyForces(DataSection& d) {
  sim::BodyForcesConstants forces{};
  forces.slipstream = {d.below(0x7DDC), d.below(0x7DD8), d.below(0x7DD0), d.below(0x7DD4)};
  forces.catchUp = {d.below(0x7DCC), d.below(0x7DC8)};
  forces.drag = {d.below(0x7DC4), d.below(0x7DC0), d.below(0x7DBC)};
  forces.rolling = {d.below(0x7DB8), d.below(0x7DB4), d.below(0x7DB0)};
  forces.landingLift = d.below(0x7DAC);
  forces.landingWheelAdd = d.below(0x7DA8);
  forces.torqueFactor = d.below(0x7DA4);
  forces.damping = {d.below(0x7DA0), d.below(0x7D9C)};
  return forces;
}

sim::BodyStepConstants bodyStep(DataSection& d) {
  sim::BodyStepConstants step{};
  step.factor = d.below(0x7D68);
  for (std::uint32_t lane = 0; lane < step.ranges.size(); ++lane) {
    const std::uint32_t first = 0x7D98 - 0x10 * lane;
    step.ranges[lane] = {d.below(first), d.below(first - 4), d.below(first - 8), d.below(first - 12)};
  }
  step.anglesLow = d.below(0x7D60);
  step.anglesHigh = d.below(0x7D64);
  step.forwardScale = d.below(0x7D5C);
  step.speedDivisor = d.below(0x7D58);
  return step;
}

sim::FollowAimConstants followAim(DataSection& d) {
  return {{d.below(0x7D14)},
          {.trackedWrap = d.wrap(0x7C54),
           .aheadOffset = d.below(0x7C44),
           .aheadWrap = d.wrap(0x7C40),
           .rateDivisor = d.below(0x7C30),
           .rateWrap = d.wrap(0x7C2C),
           .slowDivisor = d.below(0x7C1C)}};
}

sim::EngineConstants engine(DataSection& d) {
  const auto word = [&](std::uint32_t n) { return d.below(0x7A0C - 4 * n); };
  return {word(0), word(1), word(2), word(3), word(4), word(5), word(6), word(7), word(8), word(9), word(10), word(11), word(12), word(13), word(14)};
}

sim::GearboxConstants gearbox(DataSection& d) {
  const auto word = [&](std::uint32_t n) { return d.below(0x7A20 - 4 * n); };
  return {word(0), word(1), word(2), word(3), word(4)};
}

sim::DrivetrainConstants drivetrain(DataSection& d) {
  return {engine(d),
          gearbox(d),
          {d.below(0x7AA8), d.below(0x7AA4)},
          {d.below(0x7AA0), d.below(0x7A9C), d.below(0x7A98)},
          {d.below(0x7C64), d.below(0x7C68), d.below(0x7C60), d.below(0x7C5C), d.below(0x7C58)}};
}

sim::SteeringRateConstants steeringRate(DataSection& d) {
  return {d.below(0x7AF8), d.below(0x7AF4),
          {d.below(0x7AF0), d.below(0x7AEC)}, {d.below(0x7AE8), d.below(0x7AE4)},
          {d.below(0x7AE0), d.below(0x7ADC)}, {d.below(0x7AD8), d.below(0x7AD4)},
          {d.below(0x7AD0), d.below(0x7ACC), d.below(0x7AC8)},
          d.below(0x7AC4), d.below(0x7AC0), d.below(0x7ABC),
          d.below(0x7AB8), d.below(0x7AB4)};
}

sim::PlayerStepConstants playerStep(DataSection& d) {
  sim::PlayerStepConstants step{};
  step.forceLimitScale = d.below(0x7AAC);
  step.vibration = {d.below(0x7A90), d.below(0x7A8C), d.below(0x7A88)};
  step.rumble = {d.below(0x7D24), d.below(0x7D20), d.below(0x7D1C)};
  step.autopilotWidthScale = d.below(0x7A94);
  step.steeringRate = steeringRate(d);
  step.locateCeiling = d.at(kLocateCeiling);
  step.cell = {d.below(0x7B54), d.below(0x7B50), d.below(0x7B4C)};
  return step;
}

sim::ParticleTables particles(DataSection& d) {
  sim::ParticleTables tables{};
  for (std::uint32_t kind = 0; kind < tables.tints.size(); ++kind)
    for (std::uint32_t i = 0; i < kTintWords; ++i) tables.tints[kind][i] = d.integerAt(kTintTable + kind * kTintStride + i * 4);
  for (std::uint32_t i = 0; i < tables.spots.size(); ++i) tables.spots[i] = d.vectorAt(kSpotTable + i * kSpotStride);
  for (std::uint32_t c = 0; c < tables.classes.size(); ++c) {
    const std::uint32_t row = kClassRowTable + c * kClassRowStride;
    for (std::uint32_t i = 0; i < tables.classes[c].selectors.size(); ++i) tables.classes[c].selectors[i] = d.integerAt(row + 4 * i);
    tables.classes[c].dumpValue = d.at(row + kClassRowValue);
  }
  tables.wheelScatter = d.below(0x7B70);
  tables.bodySizeScale = d.below(0x7B6C);
  tables.bodyDepthScale = d.below(0x7B68);
  tables.ageing = {d.below(0x7B80), d.below(0x7B7C), d.below(0x7B78), d.below(0x7B74)};
  return tables;
}

template <std::size_t N>
void readFloats(assets::ImageReader& reader, std::uint32_t table, std::array<float, N>& out) {
  for (std::size_t i = 0; i < N; ++i) out[i] = reader.f32(table + 4 * static_cast<std::uint32_t>(i));
}

}  // namespace

core::Outcome<sim::GameConstants> loadGameConstants(const assets::ExecutableImage& image, const assets::LoaderRelease& release) {
  assets::ImageReader reader(image);
  DataSection d(reader, release.globalPointer);
  sim::GameConstants c;
  c.positionScale = release.positionScale;
  c.contact = contact(d);
  c.roadAlignment = roadAlignment(d);
  c.excursionMark = {d.below(0x79C0), {d.below(0x79AC), d.below(0x79A8), d.below(0x79A4)}};
  c.search = {d.below(0x7B00), d.below(0x7AFC)};
  c.road = {d.below(0x7B08), d.below(0x7B04)};
  readFloats(reader, kStatusCeilingTable, c.statusCeilings);
  c.cornering = cornering(d);
  c.lateralPush = lateralPush(d);
  c.track = {d.below(0x7B38)};
  c.timeStep = d.below(release.timeStepSourceBelowGlobalPointer);
  c.lanePlan = {d.at(kStartingGap), d.below(0x7CC0)};
  c.driverInput = {d.below(0x7C78), d.below(0x7C74), d.below(0x7C70), d.below(0x7C6C), {d.below(0x7C84), d.below(0x7C80)}};
  c.follow = followAim(d);
  c.drivetrain = drivetrain(d);
  c.playerStep = playerStep(d);
  c.playerSound = {d.below(0x79BC), {d.below(0x79B8), d.below(0x79B4), d.below(0x79B0)}};
  c.particles = particles(d);
  c.wheelParticleFloors = {d.below(0x7D34), d.below(0x7D30)};
  c.dumpTimer = {d.below(0x7B64)};
  c.excursion = {d.below(0x7C7C)};
  c.sparkTrigger = {d.below(0x7D38)};
  c.playerFlags = {d.below(0x7D2C), d.below(0x7D28)};
  c.bodyForces = bodyForces(d);
  readFloats(reader, kSurfaceKindTable, c.surfaceKinds);
  c.avoid = {d.below(0x7CE0), d.below(0x7CDC)};
  c.chase = {d.below(0x7CD8), d.below(0x7CD4)};
  c.approach = {d.at(kApproachLead), d.at(kApproachSoonest), d.below(0x7CF0), d.below(0x7CEC)};
  c.pulseTarget = {d.below(0x7CD0), d.below(0x7CCC), d.below(0x7CC8), d.below(0x7CC4)};
  c.bodyStep = bodyStep(d);
  c.frameQuadScale = d.below(0x7B40);
  c.edgeDamping = d.below(0x7B3C);
  c.orientation = {d.below(0x7C18), d.below(0x7C14)};
  c.wheelAim = {d.below(0x7E58), {d.below(0x7E54), d.below(0x7E50)}, {d.below(0x7E4C), d.below(0x7E44)}};
  c.shadowFrame = {d.below(0x7E64), d.below(0x7E60), d.below(0x7E5C), d.below(0x7E3C)};
  c.wheelsGround = {d.below(0x7B90), {d.below(0x7B8C), d.below(0x7B88), d.below(0x7B84)}};
  c.wheelSpin = {d.below(0x7C10), d.below(0x7C0C), d.below(0x7C08), d.below(0x7C04)};
  c.steeringAngle = {d.below(0x7BC0), d.below(0x7BBC), d.below(0x7BB8), d.below(0x7BB4)};
  readFloats(reader, kClassUnitTable, c.classUnits);
  c.detour = {d.below(0x7D18)};
  c.rules = {c.timeStep};  // gp - 0x590C is made by the boot code (not in the file) and holds the time step's value in both recordings: assumed (docs/behaviour/rules.md 6)
  c.locate = {d.below(0x7B48), d.below(0x7B44)};
  c.creation = {d.below(0x7950), d.below(0x794C), d.below(0x7948), d.below(0x7934)};
  // The game keeps two divisors of the random fractions apart (both 65536 on the disc): each is read where the game reads it.
  c.carDrawDivisor = d.below(0x7A5C);
  c.streamDrawDivisor = d.below(0x7A64);
  c.slipstreamOther = d.below(0x79D0);
  c.slipstreamFirst = d.below(0x79CC);
  c.slipstreamSecond = d.below(0x79C8);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::GameConstants>::failure(status.error);
  return core::Outcome<sim::GameConstants>::success(std::move(c));
}

}  // namespace kamata::load
