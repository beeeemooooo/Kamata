// V0 cases of the ports of the vector helpers, the game's own sine, cosine and rotation, the arctangent table and the float to int conversion: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"
#include "uncompared_scratch.h"

#include <cmath>
#include <utility>

#include "core/atan.h"
#include "core/long_reduction.h"
#include "core/trig.h"
#include "thunks/car_map.h"

namespace kamata::v1::v0case {

namespace {

constexpr std::uint32_t kWorkBlockBytes = 0x1000u;  // the work record's block in the cases that place it in the window (the game reserves 16 KB; the tree touches 3.4 KB)

// The constants beside the table of the arctangent (read through gp), and the rotations' pi/2 and polynomial coefficients.
void writeAtanConstants(Side& side) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t constants[8] = {0x3FC90FDBu, 0xBFC90FDBu, 0x40490FDBu, 0x467FFC00u, 0x40490FDBu, 0x467FFC00u, 0x3FC90FDBu, 0x3FC90FDBu};
  for (unsigned i = 0; i < 8; ++i) setGlobal(side, -0x7A84 + 4 * static_cast<std::int32_t>(i), constants[i]);
}
void writeRotationData(Side& side) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  for (std::int32_t offset : {-0x6BB4, -0x6BB0, -0x6BAC}) setGlobal(side, offset, 0x3FC90FDBu);  // pi/2, one per axis
  const std::uint32_t coefficients[4] = {0x362E9C14u, 0xB94FB21Fu, 0x3C08873Eu, 0xBE2AAAA4u};
  for (unsigned i = 0; i < 4; ++i) side.mem.write32(0x316D40u + 4 * i, coefficients[i]);
}
// The attitude cases need real angles (the table of atan(i / 16383), written once per side: the check of its last entry relies on every
// other fixture that writes the table writing a different last entry), where 0x2118B8's own case fills it with noise.
void prepareAtanData(Side& side) {
  writeAtanConstants(side);
  writeRotationData(side);
  const std::uint32_t last = 0x2E2820u + 4 * 16383u;
  if (side.mem.read32(last) == f32_bits(std::atan(1.0f))) return;
  for (std::uint32_t i = 0; i < 16384; ++i) side.mem.write32(0x2E2820u + 4 * i, f32_bits(std::atan(static_cast<float>(i) / 16383.0f)));
}
// The tables the long reduction (0x2CDC30) loads from the game's data: the bytes of 2/pi (its caller passes their address), the counts of
// pieces by precision and pi/2 in pieces.
constexpr std::uint32_t kTwoOverPiTable = 0x331120u, kTermCounts = 0x331508u, kPio2PieceTable = 0x331518u;
void writeLongReductionTables(Side& side) {
  for (std::uint32_t i = 0; i < core::kTwoOverPi.size(); ++i) side.mem.write32(kTwoOverPiTable + 4 * i, static_cast<std::uint32_t>(core::kTwoOverPi[i]));
  for (std::uint32_t i = 0; i < core::kInitialTerms.size(); ++i) side.mem.write32(kTermCounts + 4 * i, static_cast<std::uint32_t>(core::kInitialTerms[i]));
  for (std::uint32_t i = 0; i < core::kPio2Pieces.size(); ++i) side.mem.write32(kPio2PieceTable + 4 * i, f32_bits(core::kPio2Pieces[i]));
}
void writeReductionTable(Side& side) {
  for (unsigned i = 0; i < 32; ++i) side.mem.write32(0x331438u + 4 * i, core::trig_detail::kNpio2Hw[i]);
}
// The C library's arctangent (0x2CAF40, 0x2CD298, 0x2CBB60): its tables at 0x330D78 (the high and low parts for four ranges, then the eleven coefficients),
// minus zero at 0x331118, the library's mode word at 0x331628 (any of the four values: the game's data holds 1) and the cell errno lives in.
void atanFixup(Side& side, Rng& rng) {
  for (unsigned i = 0; i < core::atan_detail::kHighBits.size(); ++i) side.mem.write32(0x330D78u + 4 * i, core::atan_detail::kHighBits[i]);
  for (unsigned i = 0; i < core::atan_detail::kLowBits.size(); ++i) side.mem.write32(0x330D88u + 4 * i, core::atan_detail::kLowBits[i]);
  for (unsigned i = 0; i < core::atan_detail::kCoefficientBits.size(); ++i) side.mem.write32(0x330D98u + 4 * i, core::atan_detail::kCoefficientBits[i]);
  side.mem.write32(0x331118u, 0x80000000u);
  static const std::int32_t modes[] = {-1, 0, 1, 2};  // the four values of core::MathLibraryMode
  side.mem.write32(0x331628u, static_cast<std::uint32_t>(modes[rng.below(4)]));
  side.mem.write32(0x3182CCu, kPointee + 0x400u);  // errno
  if (rng.below(8) == 0) {                          // the origin, with each sign: random floats do not reach it
    side.ctx.f[12] = f32_from_bits(rng.coin() ? 0x80000000u : 0u);
    side.ctx.f[13] = f32_from_bits(rng.coin() ? 0x80000000u : 0u);
  }
}
void atan2TableFixup(Side& side, Rng& rng) {
  writeAtanConstants(side);
  // The game's table of the arctangent, at the address the code loads it from: the values do not matter to the comparison.
  for (std::uint32_t i = 0; i < 16384; ++i) side.mem.write32(0x2E2820u + 4 * i, gen_float_bits(rng, Domain::Moderate));
}
// Rotation about an axis: the polynomial's coefficients (static data) and pi/2 (a global of the game); the output matrix is the
// input matrix or does not overlap it.
void rotationFixup(Side& side, Rng& rng) {
  writeRotationData(side);
  const std::uint32_t in = kWindow + 16 * rng.below(8);
  SET_GPR_U32(&side.ctx, 5, in);
  SET_GPR_U32(&side.ctx, 4, rng.coin() ? in : in + 0x80u);
}
// The attitude functions: three aligned slots for the vectors and the matrix, the work record the global at gp - 0x5928 points at, and
// the game's data of the arctangent and the rotations.
void attitudeFixup(Side& side, Rng&) {
  prepareAtanData(side);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x100u);
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x200u);
  SET_GPR_U32(&side.ctx, 6, kWindow + 0x300u);
  setGlobal(side, -0x5928, kWindow + 0x1000u);
}
void carAttitudeFixup(Side& side, Rng&) {
  prepareAtanData(side);
  SET_GPR_U32(&side.ctx, 4, kCar);
  setGlobal(side, -0x5928, kWindow + 0x1000u);
}
// The lateral push: the car, the work record, the thresholds and a slip that lands on both sides of the limits.
void lateralPushFixup(Side& side, Rng& rng) {
  attitudeFixup(side, rng);
  // The work record (4 KiB) must not cover the rotations' pi/2 (the words from window + 0x104C) and must not overlap the car's block (0xEE0
  // bytes: the stage reads both whole), so it sits at window + 0x1400 and the car above it.
  constexpr std::uint32_t kWork = kWindow + 0x1400u;
  constexpr std::uint32_t car = kWork + kWorkBlockBytes;  // 0x2400 .. 0x32E0 of the window
  static_assert(car > kWork && car + kCarBlockBytes <= kWindow + kWindowBytes, "the car and the work record are disjoint and inside the window");
  SET_GPR_U32(&side.ctx, 4, car);
  setGlobal(side, -0x5928, kWork);
  static const float slips[] = {0.0f, -0.0f, 0.2f, -0.45f, 0.8f, -1.2f, 2.0f};
  side.mem.write32(car + 0xE98u, f32_bits(slips[rng.below(7)]));
  static const float speeds[] = {0.0f, 4.0f, 9.0f, 10.0f, 30.0f};
  side.mem.write32(car + 0xCA8u, f32_bits(speeds[rng.below(5)]));
  const float constants[8] = {0.9f, 1.5f, 0.5f, 0.7f, 1.3f, 0.6f, 1.1f, 0.05f};
  for (unsigned i = 0; i < 8; ++i) setGlobal(side, -0x7D10 + 4 * static_cast<std::int32_t>(i), f32_bits(constants[i]));
}
// The segments of the course: the table of starts and the table of records, the point and the flag word.
void segmentTablesFixup(Side& side, Rng& rng) {
  writeRotationData(side);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x591C, kWindow + 0x400u);
  setGlobal(side, -0x5920, kWindow + 0x800u);
  for (std::uint32_t i = 0; i < 8; ++i) {
    for (std::uint32_t lane = 0; lane < 4; ++lane) side.mem.write32(kWindow + 0x400u + 0x40u * i + 4 * lane, moderateBits(rng, 4));
    const std::uint32_t at = kWindow + 0x800u + 0x28u * i;
    side.mem.write32(at + 0x18u, f32_bits(0.01f * static_cast<float>(static_cast<int>(rng.below(600)) - 300)));
    side.mem.write32(at + 0x1Cu, f32_bits(5.0f + 0.5f * static_cast<float>(rng.below(30))));
    side.mem.write32(at + 0x20u, f32_bits(0.01f * static_cast<float>(rng.below(10))));
    for (const std::uint32_t offset : {0x8u, 0xCu, 0x10u, 0x14u}) side.mem.write32(at + offset, f32_bits(1.0f + 0.5f * static_cast<float>(rng.below(12))));
  }
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 1u : 0u);
}
void segmentCoordinatesFixup(Side& side, Rng& rng) {
  segmentTablesFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x1800u);  // not over the rotations' pi/2 (window + 0x104C)
  side.mem.write32(kWindow + 0x1880u, rng.below(8));
}
void carTrackKeyFixup(Side& side, Rng& rng) {
  segmentTablesFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kCar);
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
  side.mem.write32(kCar + 0x1E8u, rng.below(100000));
  side.mem.write32(kCar + 0x1F4u, rng.below(100000));
  side.mem.write32(kCar + 0x214u, rng.below(3));
  setGlobal(side, -0x5934, 1 + rng.below(60));
  setGlobal(side, -0x7B38, f32_bits(0.01f * static_cast<float>(1 + rng.below(20))));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
}
// The game's angle constants, read by the angle difference (gp - 0x7A58) and by the wrap of the course's interpolation (gp - 0x7B34).
void writeAngleConstants(Side& side) {
  const std::uint32_t piWords[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) {
    setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), piWords[i]);
    setGlobal(side, -0x7B34 + 4 * static_cast<std::int32_t>(i), piWords[i]);
  }
}
// The aim ahead: the course's tables (eight nodes), the lanes' records and shifts, and a car on a node with its fraction, mode, sideways
// values and the data of the game's sine and cosine.
void aimAheadFixup(Side& side, Rng& rng) {
  segmentTablesFixup(side, rng);
  prepareAtanData(side);
  writeReductionTable(side);
  setGlobal(side, -0x592C, 8);
  setGlobal(side, -0x7D14, f32_bits(0.01f));
  writeAngleConstants(side);
  const std::uint32_t lanes = kWindow + 0xC00u;
  side.mem.write32(0x1DC0058u, lanes);
  for (std::uint32_t i = 0; i < 8; ++i) {
    side.mem.write32(lanes + 0x20u * i, rng.u32() & 0x03FF83FFu);  // the shifts are halfwords, some negative
    side.mem.write32(lanes + 0x20u * i + 4u, rng.u32() & 0x000003FFu);
    side.mem.write32(lanes + 0x20u * i + 0x18u, f32_bits(0.5f * static_cast<float>(rng.below(20))));
    side.mem.write32(lanes + 0x20u * i + 0x1Cu, f32_bits(0.5f * static_cast<float>(rng.below(20))));
  }
  SET_GPR_U32(&side.ctx, 4, kCar);
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
  static const float fractions[] = {0.0f, 0.25f, 0.5f, 0.999f, 1.0f};
  side.mem.write32(kCar + 0x1D0u, f32_bits(fractions[rng.below(5)]));
  side.mem.write32(kCar + 0xE20u, rng.below(4) == 0 ? 2u : rng.below(2));
  static const float sides[] = {0.0f, -0.0f, 0.5f, -1.0f, 1.5f, -3.0f};
  side.mem.write32(kCar + 0xE2Cu, f32_bits(sides[rng.below(6)]));
  side.mem.write32(kCar + 0xE34u, f32_bits(sides[rng.below(6)]));
  // The matrix is a rotation (0x2020B8 builds it): its last row has no translation, so the stale w lane of the generated function's
  // stack, which the port takes as zero, does not reach the result. Without this a case run after another that used the stack differs.
  for (const std::uint32_t offset : {0x260u, 0x264u, 0x268u}) side.mem.write32(kCar + offset, 0u);
}
// The aim at a node (0x211060): the same course and car, a node offset in a1 and the direction halfword and the sideways value of the car.
// The height of the point is the generated 0x20ACE8's, which both sides run.
void nodeAimFixup(Side& side, Rng& rng) {
  aimAheadFixup(side, rng);
  static const float sides[] = {0.0f, -0.0f, 0.5f, -1.0f, 1.5f, -3.0f};
  SET_GPR_U32(&side.ctx, 5, rng.below(10));
  side.mem.write32(kCar + 0x1E4u, rng.coin() ? 0u : 1u + rng.below(30000));
  side.mem.write32(kCar + 0x1CCu, f32_bits(sides[rng.below(6)]));
}
// The autopilot (0x211388): the players' car table and pad slots, the direction word, the scale of the sideways value, the car's angle and
// pad word.
void autopilotFixup(Side& side, Rng& rng) {
  nodeAimFixup(side, rng);
  const std::uint32_t player = rng.below(4);
  SET_GPR_U32(&side.ctx, 4, player);
  side.mem.write32(0x1DBFCE0u + 0x38u + 4u * player, kCar);
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 0u : 1u + rng.below(30000));
  setGlobal(side, -0x7A94, f32_bits(rng.coin() ? 1.0f : 0.5f));
  static const float angles[] = {0.0f, 0.3f, -1.0f, 2.5f, -3.0f, 3.1f, 6.0f, -7.0f, 0.1f, -0.1f};
  side.mem.write32(kCar + 0x3D4u, f32_bits(angles[rng.below(10)]));
}
// The follow of the aimed angle: the same, and the angles, rates, limits and wraps of a car that three or fewer wheels touch the ground.
void followAimFixup(Side& side, Rng& rng) {
  aimAheadFixup(side, rng);
  static const float angles[] = {0.0f, 0.3f, -1.0f, 2.5f, -3.0f, 3.1f, 6.0f, -7.0f};
  for (const std::uint32_t offset : {0xE98u, 0xE9Cu, 0x24u, 0xEB4u, 0x3D4u, 0xF0u, 0xF8u}) side.mem.write32(kCar + offset, f32_bits(angles[rng.below(8)]));
  side.mem.write32(kCar + 0xC44u, rng.below(7));
  side.mem.write32(kCar + 0xCB8u, f32_bits(0.5f));
  side.mem.write32(kCar + 0xCBCu, f32_bits(-0.5f));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  const float pi = 3.14159274f;
  const float constants[15] = {pi, 2.0f * pi, -pi, 2.0f * pi, 0.1f, pi, 2.0f * pi, -pi, 2.0f * pi, 2.0f, 3.0f, 6.0f, -3.0f, 6.0f, 4.0f};
  for (unsigned i = 0; i < 15; ++i) setGlobal(side, -0x7C54 + 4 * static_cast<std::int32_t>(i), f32_bits(constants[i]));
}
// The segment search: the tables of eight nodes (points; the edge offsets are halfwords at +0x10 and +0x38 of a node), the scale and the
// threshold, and the car at a node. One node and the one after it have no offsets, which ends any search that reaches them.
void segmentSearchFixup(Side& side, Rng& rng) {
  segmentTablesFixup(side, rng);
  setGlobal(side, -0x592C, 8);
  setGlobal(side, -0x7B00, f32_bits(0.01f * static_cast<float>(1 + rng.below(100))));
  static const float thresholds[] = {0.0f, 0.5f, 100.0f, -0.0f};
  setGlobal(side, -0x7AFC, f32_bits(thresholds[rng.below(4)]));
  const std::uint32_t winner = rng.below(8);
  for (const std::uint32_t node : {winner, (winner + 1) % 8}) {
    for (const std::uint32_t offset : {0x10u, 0x14u, 0x38u, 0x3Cu}) side.mem.write32(kWindow + 0x400u + 0x40u * node + offset, 0u);
  }
  SET_GPR_U32(&side.ctx, 4, kCar);
  side.mem.write32(kCar + 0xB4u, rng.below(8));
}
// The change of segment (0x20C358): the search's tables and the work record it runs on, the segment lengths, the car's key, the last key,
// the running total and the ring the key laps in.
void segmentChangeFixup(Side& side, Rng& rng) {
  segmentSearchFixup(side, rng);
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
  setGlobal(side, -0x5928, kWindow + 0x1000u);
  setGlobal(side, -0x5934, 1 + rng.below(3));
  static const std::int32_t lengths[] = {0, 40, 150, 700, 1900, 2500};
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(kWindow + 0x800u + 0x28u * i, static_cast<std::uint32_t>(lengths[rng.below(6)]));
  static const std::int32_t keys[] = {-9000, -4000, -1, 0, 50, 3000, 5990, 6000, 8000};
  side.mem.write32(kCar + 0x1E8u, static_cast<std::uint32_t>(keys[rng.below(9)]));
  side.mem.write32(kCar + 0x200u, static_cast<std::uint32_t>(keys[rng.below(9)]));
  static const std::int32_t totals[] = {0, 1000, 1999999000, 1999999999, 2000000000};
  side.mem.write32(kCar + 0x1FCu, static_cast<std::uint32_t>(totals[rng.below(5)]));
}
// The segment frame (0x20B4F8): the search's tables and a work record, the data of the arctangent for the view matrix, the scale of the
// quad's corners and a record that starts at a segment, with a value of either sign (which way round the frame is made) and the corner
// indices of the last time kept small (they index the table of corners: the mark walk may leave them as they are).
void segmentFrameFixup(Side& side, Rng& rng) {
  segmentSearchFixup(side, rng);
  prepareAtanData(side);
  setGlobal(side, -0x5928, kWindow + 0x1000u);
  setGlobal(side, -0x7B40, f32_bits(0.01f * static_cast<float>(1 + rng.below(10))));
  side.mem.write32(kCar + 0x28u, rng.below(8));
  side.mem.write32(kCar + 0x38u, 1 + rng.below(4));
  side.mem.write32(kCar + 0x3Cu, 1 + rng.below(4));
}
// The record at the start of the scratchpad (0x20AD90, 0x20AD40): the search's tables, the data of the arctangent and the constants of
// 0x20E300, which the first calls last (the same course data), a segment to start from and the position, in the scratchpad.
void scratchRecordFixup(Side& side, Rng& rng) {
  segmentSearchFixup(side, rng);
  prepareAtanData(side);
  setGlobal(side, -0x5928, kWindow + 0x1000u);
  setGlobal(side, -0x7B40, f32_bits(0.01f * static_cast<float>(1 + rng.below(10))));
  setGlobal(side, -0x7B08, f32_bits(0.01f * static_cast<float>(1 + rng.below(10))));
  setGlobal(side, -0x7B04, f32_bits(rng.coin() ? 0.0f : 0.5f));
  writeScratchpad32(side, 0xB4u, rng.below(8));
  SET_GPR_U32(&side.ctx, 4, 0x70000000u);
}
// 0x20AD40 takes the position as a pointer and the segment as a word.
void scratchSetupFixup(Side& side, Rng& rng) {
  scratchRecordFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x100u);
  SET_GPR_U32(&side.ctx, 5, rng.below(8));
}
// The nearest segment (0x20ADD0, 0x20AFB0): a course of 1 to 200 nodes in the window (their points and edge halfwords are the window's
// noise), the scale, the threshold (some always reached, some never) and the largest float the coarse samples must beat.
void segmentLocateFixup(Side& side, Rng& rng) {
  writeRotationData(side);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x591C, kWindow + 0x400u);
  const std::uint32_t count = 1 + rng.below(200);
  setGlobal(side, -0x592C, count);
  setGlobal(side, -0x7B48, f32_bits(0.01f * static_cast<float>(1 + rng.below(100))));
  static const float thresholds[] = {-1.0e9f, -0.0001f, 0.0f, 5.0f, 1.0e9f};
  setGlobal(side, -0x7B44, f32_bits(thresholds[rng.below(5)]));
  side.mem.write32(0x333B14u, 0x7F7FFFFFu);
  SET_GPR_U32(&side.ctx, 5, rng.below(count));  // 0x20AFB0 starts at a node of the course
  SET_GPR_U32(&side.ctx, 6, rng.below(40));
}
// 0x20ACE8: the direction and the position as vectors in the window, the nearest-segment data, the data of the arctangent, and the
// scratchpad record 0x20A270 then works on (the tables it walks are the course's: 1 to 200 nodes, by segmentLocateFixup).
void locateGlueFixup(Side& side, Rng& rng) {
  segmentLocateFixup(side, rng);
  prepareAtanData(side);
  setGlobal(side, -0x5928, kWindow + 0x1000u);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x100u);
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x200u);
}
// The contact with the edge of the course (0x20B850): the segment frame's data with the frame record inside the work record (0x880 on),
// the car's two values that decide whether the wheels are tested (about half the cases), its segment and damping.
void boundaryContactFixup(Side& side, Rng& rng) {
  segmentFrameFixup(side, rng);
  const std::uint32_t frame = kWindow + 0x1000u + 0x880u;
  side.mem.write32(frame + 0x38u, 1 + rng.below(4));
  side.mem.write32(frame + 0x3Cu, 1 + rng.below(4));
  // the depth of the side the frame is not made for stays from the last time, with that side's normal: mostly not in contact, sometimes
  // in contact with a unit normal (a noise normal would reach the unmodelled fallback of the square root, arithmetic.md 6.10)
  static const float normals[3][3] = {{0.0f, 0.0f, 1.0f}, {0.6f, 0.8f, 0.0f}, {-0.36f, 0.48f, 0.8f}};
  for (const std::uint32_t slot : {0x20u, 0x24u}) {
    side.mem.write32(frame + slot, f32_bits(rng.below(4) == 0 ? -1.0f : 1.0f));
    const float* unit = normals[rng.below(3)];
    for (std::uint32_t lane = 0; lane < 3; ++lane) side.mem.write32(frame + (slot == 0x20u ? 0xB0u : 0xC0u) + 4 * lane, f32_bits(unit[lane]));
    side.mem.write32(frame + (slot == 0x20u ? 0xB0u : 0xC0u) + 12, 0u);
  }
  static const float lifts[] = {0.0f, 1.0f, 2.9f, 3.0f};
  static const float heights[] = {-1.0f, 0.0f, 1.0f, 5.0f};
  side.mem.write32(kCar + 0x78u, f32_bits(lifts[rng.below(4)]));
  side.mem.write32(kCar + 0x1DCu, f32_bits(heights[rng.below(4)]));
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
  setGlobal(side, -0x7B3C, f32_bits(0.25f * static_cast<float>(1 + rng.below(8))));
  SET_GPR_U32(&side.ctx, 4, kCar);
}
// The overlap of two cars' footprints (0x20CA88): the thresholds, the work record, and two car records in the window. Three cases in
// four have flat squares in the plane (x and z, the corner order and winding the test expects) moved by a translation, so that all four answers
// occur; the others are noise.
void quadOverlapFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x5928, kWindow + 0x3000u);  // the work record (0x1000 bytes) and the two cars' views (0xE18 bytes each) share no byte
  setGlobal(side, -0x7B24, f32_bits(0.0001f));
  setGlobal(side, -0x7B20, f32_bits(rng.coin() ? 0.0001f : 0.5f));
  side.mem.write32(0x333B18u, 0x80000000u);
  const std::uint32_t cars[2] = {kWindow + 0x1000u, kWindow + 0x2000u};
  SET_GPR_U32(&side.ctx, 4, cars[0]);
  SET_GPR_U32(&side.ctx, 5, cars[1]);
  if (rng.below(4) == 0) return;
  for (const std::uint32_t car : cars) {
    const float half = 1.0f + static_cast<float>(rng.below(3));
    const float corners[4][2] = {{-half, half}, {half, half}, {-half, -half}, {half, -half}};
    for (std::uint32_t i = 0; i < 4; ++i) {
      const float point[4] = {corners[i][0], 0.0f, corners[i][1], 1.0f};
      for (std::uint32_t lane = 0; lane < 4; ++lane) side.mem.write32(car + 0x50u + 0x10u * i + 4 * lane, f32_bits(point[lane]));
    }
    const float translation[2] = {static_cast<float>(static_cast<int>(rng.below(9)) - 4), static_cast<float>(static_cast<int>(rng.below(9)) - 4)};
    for (std::uint32_t row = 0; row < 4; ++row) {
      const float matrixRow[4] = {row == 0 ? 1.0f : 0.0f, row == 1 ? 1.0f : 0.0f, row == 2 ? 1.0f : 0.0f, 0.0f};
      for (std::uint32_t lane = 0; lane < 4; ++lane) {
        const float value = row == 3 ? (lane == 0 ? translation[0] : lane == 2 ? translation[1] : lane == 3 ? 1.0f : 0.0f) : matrixRow[lane];
        side.mem.write32(car + 0x3E0u + 0x10u * row + 4 * lane, f32_bits(value));
      }
    }
  }
}
// The lane and the road under a car (0x20E300): the course's tables (eight nodes whose lane points and flags are the window's noise),
// the scale and the threshold (some always reached, some never), a record with its segment, and the data of the segment coordinates
// that the third lane calls for.
void roadLaneFixup(Side& side, Rng& rng) {
  segmentTablesFixup(side, rng);
  setGlobal(side, -0x592C, 8);
  setGlobal(side, -0x7B08, f32_bits(0.01f * static_cast<float>(1 + rng.below(10))));
  static const float thresholds[] = {-1.0e9f, -0.5f, 0.0f, 0.5f, 1.0e9f};
  setGlobal(side, -0x7B04, f32_bits(thresholds[rng.below(5)]));
  const std::uint32_t record = kWindow + 0x1600u;
  SET_GPR_U32(&side.ctx, 4, record);
  side.mem.write32(record + 0xB0u, rng.below(8));
}
// The contact of a car with the others (0x20D028): up to three cars in a region of their own (the window has the game's globals in it, which
// the cars' records would overlap),  in the race's sorted list in a random order and from a
// random place, with keys on a ring that is sometimes wide enough for the gap test to fail, small values, heights, positions and
// headings (the rest of their records is the window's noise), footprints that are squares at the car's place and matrices that are
// translations, so that every branch of the pair test occurs.
constexpr std::uint32_t kContactCars = 0x300000u;
constexpr std::uint32_t kContactCarBytes = 0x2AC0u;
void carContactFixup(Side& side, Rng& rng) {
  writeRotationData(side);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x5928, kWindow + 0x100u);
  setGlobal(side, -0x5934, rng.coin() ? 40u : 1700u);
  setGlobal(side, -0x7B1C, f32_bits(0.1f));
  setGlobal(side, -0x7B18, f32_bits(0.1f));
  setGlobal(side, -0x7B14, f32_bits(0.05f));
  setGlobal(side, -0x7B24, f32_bits(0.0001f));
  setGlobal(side, -0x7B20, f32_bits(0.0001f));
  side.mem.write32(0x333B1Cu, 0x80000000u);
  side.mem.write32(0x333B18u, 0x80000000u);
  const std::uint32_t cars[3] = {kContactCars, kContactCars + 0xE40u, kContactCars + 0x1C80u};
  const std::uint32_t count = 2 + rng.below(2);
  side.mem.write32(0x1DBFD14u, count);
  std::uint32_t order[3] = {0, 1, 2};
  for (std::uint32_t i = count - 1; i > 0; --i) std::swap(order[i], order[rng.below(i + 1)]);
  for (std::uint32_t i = 0; i < count; ++i) side.mem.write32(0x1DC0B84u + 4 * i, cars[order[i]]);
  side.mem.write32(0x1DC0BBCu, rng.below(count + 1));
  SET_GPR_U32(&side.ctx, 4, cars[0]);
  static const float values[] = {0.0f, 1.0f, 2.0f, 7.0f};
  static const float heights[] = {0.0f, 0.5f, -0.5f, 1.5f, 3.0f, -3.0f};
  static const float angles[] = {-1.0f, 0.0f, 0.5f, 2.0f};
  for (std::uint32_t c = 0; c < 3; ++c) {
    const std::uint32_t car = cars[c];
    for (std::uint32_t offset = 0; offset < 0xE40u; offset += 4) side.mem.write32(car + offset, moderateBits(rng, 4));  // the region's noise is not moderate
    const float x = 0.5f * static_cast<float>(static_cast<int>(rng.below(9)) - 4);
    const float z = 0.5f * static_cast<float>(static_cast<int>(rng.below(9)) - 4);
    const float y = heights[rng.below(6)];
    side.mem.write32(car + 0x10u, f32_bits(x));
    side.mem.write32(car + 0x14u, f32_bits(y));
    side.mem.write32(car + 0x18u, f32_bits(z));
    side.mem.write32(car + 0x1Cu, f32_bits(1.0f));
    side.mem.write32(car + 0x1B8u, c);
    side.mem.write32(car + 0x1CCu, f32_bits(values[rng.below(4)]));
    side.mem.write32(car + 0x1F0u, rng.below(1700));
    side.mem.write32(car + 0x1E4u, rng.below(3) == 0 ? 0x10000u : 0u);
    side.mem.write32(car + 0x24u, f32_bits(angles[rng.below(4)]));
    side.mem.write32(car + 0x44u, f32_bits(angles[rng.below(4)]));
    side.mem.write32(car + 0xE08u, rng.below(3) == 0 ? 1u << rng.below(8) : 0u);
    side.mem.write32(car + 0xE10u, rng.below(4) == 0 ? 1u << rng.below(3) : 0u);
    side.mem.write32(car + 0xE14u, rng.below(100));
    const float half = 1.0f + static_cast<float>(rng.below(3));
    const float corners[4][2] = {{-half, half}, {half, half}, {-half, -half}, {half, -half}};
    for (std::uint32_t i = 0; i < 4; ++i) {
      const float point[4] = {corners[i][0], 0.0f, corners[i][1], 1.0f};
      for (std::uint32_t lane = 0; lane < 4; ++lane) side.mem.write32(car + 0x50u + 0x10u * i + 4 * lane, f32_bits(point[lane]));
    }
    for (std::uint32_t row = 0; row < 4; ++row) {
      for (std::uint32_t lane = 0; lane < 4; ++lane) {
        const float value = row == 3 ? (lane == 0 ? x : lane == 2 ? z : lane == 3 ? 1.0f : 0.0f) : (row == lane ? 1.0f : 0.0f);
        side.mem.write32(car + 0x3E0u + 0x10u * row + 4 * lane, f32_bits(value));
      }
    }
  }
}
// The frames of the car from the slope under it (0x2020B8): the data of the arctangent and the rotations, the wheels' contact words and the
// record of the wheel spin, and the tables the car's place along the course (0x20BFB0, which it ends in) reads.
void slopeFrameFixup(Side& side, Rng& rng) {
  carTrackKeyFixup(side, rng);
  prepareAtanData(side);
  for (const std::uint32_t offset : {0x570u, 0x750u, 0x930u, 0xB10u}) side.mem.write32(kCar + offset, rng.coin() ? 0u : 1u);
  side.mem.write32(kCar + 0xD6Cu, kWindow + 0x3000u);
  side.mem.write32(kWindow + 0x3004u, rng.below(4));
}
// The cornering push (0x2023E0): the same data and the reduction table of the cosine, the work record, the tuning record and the constants.
void corneringFixup(Side& side, Rng& rng) {
  attitudeFixup(side, rng);
  writeReductionTable(side);
  SET_GPR_U32(&side.ctx, 4, kCar);
  side.mem.write32(kCar + 0xE50u, kWindow + 0x3000u);
  side.mem.write32(kWindow + 0x30F4u, f32_bits(0.5f * static_cast<float>(1 + rng.below(6))));
  side.mem.write32(kWindow + 0x30F8u, f32_bits(20.0f * static_cast<float>(1 + rng.below(12))));
  side.mem.write32(kWindow + 0x30FCu, f32_bits(0.25f * static_cast<float>(rng.below(6))));
  side.mem.write32(kCar + 0xC6Cu, f32_bits(0.5f * static_cast<float>(1 + rng.below(6))));
  static const float speeds[] = {0.0f, 4.0f, 9.0f, 10.0f, 30.0f};
  side.mem.write32(kCar + 0xCA8u, f32_bits(speeds[rng.below(5)]));
  const float constants[7] = {1.5f, 3.1f, 1.0f, 0.9f, 1.1f, 0.5f, 2.0f};
  for (unsigned i = 0; i < 7; ++i) setGlobal(side, -0x7DF8 + 4 * static_cast<std::int32_t>(i), f32_bits(constants[i]));
}
// How a car lies on the road (0x203A80): the course's records with an angle at +4, the car's node, angle and numbers, the limits, the offset and
// the wrap of the angle, and the environment of the height look-up (0x20AD40) it ends in.
void roadAlignmentFixup(Side& side, Rng& rng) {
  scratchRecordFixup(side, rng);
  writeAngleConstants(side);
  SET_GPR_U32(&side.ctx, 4, kCar);
  static const float angles[] = {0.0f, 0.3f, -1.0f, 2.5f, -3.0f, 3.1f, 6.0f, -7.0f};
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(kWindow + 0x800u + 0x28u * i + 4u, f32_bits(angles[rng.below(8)]));
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
  side.mem.write32(kCar + 0x24u, f32_bits(angles[rng.below(8)]));
  const float constants[7] = {0.7f, rng.coin() ? 0.0f : 0.3f, 3.14159274f, 6.28318548f, -3.14159274f, 6.28318548f, 0.7f};
  for (unsigned i = 0; i < 7; ++i) setGlobal(side, -0x7D54 + 4 * static_cast<std::int32_t>(i), f32_bits(constants[i]));
}
// A wheel placed on the course (0x208308): the look-up's environment, the car and one of its wheel records, the work record's search record.
void viewPlacementFixup(Side& side, Rng& rng) {
  scratchRecordFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 5, kCar + 0x4C0u + 0x1E0u * rng.below(4));  // one of the car's wheel records
  side.mem.write32(kCar + 0x1BCu, rng.below(8));
}
// The wheels meet the ground (0x2086A0): a view placed for each wheel (0x208308's environment), the contact words and kinds of the wheels,
// the surface word, the roughness constants, the time step and the angle constants of the spring code.
void wheelsGroundFixup(Side& side, Rng& rng) {
  viewPlacementFixup(side, rng);
  writeAngleConstants(side);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7A5C, f32_bits(65536.0f));
  setGlobal(side, -0x7B90, f32_bits(rng.coin() ? 0.0f : 1000.0f));
  const float roughness[3] = {0.7f, 0.5f, 0.3f};
  for (unsigned i = 0; i < 3; ++i) setGlobal(side, -0x7B8C + 4 * static_cast<std::int32_t>(i), f32_bits(roughness[i]));
  side.mem.write32(0x1DBFCF8u, rng.below(3) == 0 ? 6u : 2u);
  side.mem.write32(kCar + 0xE18u, rng.u32());
  for (std::uint32_t wheel = 0; wheel < 4; ++wheel) {
    side.mem.write32(kCar + 0x570u + 0x1E0u * wheel, rng.coin() ? 0u : 1u);
    side.mem.write32(kCar + 0x574u + 0x1E0u * wheel, rng.below(5));
  }
}
// The orientation step (0x207570): the car's angles in and out (a0 and a1 are the same address, as the body step passes them), the change in the
// work record, and the two limits, which land on both sides of the change. The angles are within 3 and the change within 6 (the game's rotations
// of an angle of 30 give vectors whose squares overflow, where the PS2's float clamps and IEEE's does not). Only the path the tree takes is driven;
// the 203560 case checks that the body step passes exactly these addresses (its recorder for 0x207570).
void orientationFixup(Side& side, Rng& rng) {
  prepareAtanData(side);
  constexpr std::uint32_t kWork = kWindow + 0x3000u;  // clear of the car (window + 0x2000, 0xEE0 bytes)
  setGlobal(side, -0x5928, kWork);
  SET_GPR_U32(&side.ctx, 4, kCar + 0x20u);
  SET_GPR_U32(&side.ctx, 5, kCar + 0x20u);
  SET_GPR_U32(&side.ctx, 6, kWork + 0xB0u);
  for (const std::uint32_t slot : {kCar + 0x20u, kWork + 0xB0u}) {
    const float reach = slot == kCar + 0x20u ? 3.0f : 6.0f;
    for (std::uint32_t lane = 0; lane < 3; ++lane)
      side.mem.write32(slot + 4 * lane, f32_bits(reach * (static_cast<float>(rng.below(2001)) - 1000.0f) / 1000.0f));
  }
  static const float limits[] = {0.0f, 0.5f, 4.0f, 100.0f};
  setGlobal(side, -0x7C18, f32_bits(limits[rng.below(4)]));
  setGlobal(side, -0x7C14, f32_bits(limits[rng.below(4)]));
}
// The direction spread over the wheels (0x207F38): the car, the work record (clear of the rotations' pi/2), the data of the arctangent and
// the rotations, and the wheels' contact words, which are mostly set.
void wheelSpreadFixup(Side& side, Rng& rng) {
  prepareAtanData(side);
  SET_GPR_U32(&side.ctx, 4, kCar);
  setGlobal(side, -0x5928, kWindow + 0x3000u);  // the whole work record (3.4 KB mapped) clear of the car (window + 0x2000, 0xEE0 bytes)
  for (std::uint32_t wheel = 0; wheel < 4; ++wheel) side.mem.write32(kCar + 0x570u + 0x1E0u * wheel, rng.below(3) == 0 ? 0u : 1u);
}
// The step of a car's body (0x203560): its callees (the orientation step, the wheels on the ground, the attitude, the segment change, 0x2078C8
// and the jump into 0x20A0B8) are recorders on both sides: each writes the registers it was entered with and a count into a slot of the log,
// so the case compares the arithmetic of the function and the order and arguments of its calls.
constexpr std::uint32_t kStepLog = kWindow + 0x2F00u;  // past the car (window + 0x2000, 0xEE0 bytes), clear of the work record at window + 0x3000
template <unsigned Slot, unsigned Registers>
void recordStepCall(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t at = kStepLog + 16u * Slot;
  for (unsigned n = 0; n < Registers; ++n) runtime->guestStore<std::uint32_t>(rdram, at + 4 * n, GPR_U32(ctx, 4 + n));
  runtime->guestStore<std::uint32_t>(rdram, at + 12, runtime->guestLoad<std::uint32_t>(rdram, at + 12) + 1);
  ctx->pc = GPR_U32(ctx, 31);
}
// The car: its angles within 3, an angular rate and velocity of moderate size, the pull ranges of the angular change, the limits of the
// angles, the factors, the mode word, and the data of the arctangent and the rotations.
void bodyStepFixup(Side& side, Rng& rng) {
  prepareAtanData(side);
  SET_GPR_U32(&side.ctx, 4, kCar);
  setGlobal(side, -0x5928, kWindow + 0x3000u);  // clear of the car (window + 0x2000) and of the log (window + 0x2F00)
  side.runtime.registerFunction(0x207570u, &recordStepCall<0, 3>);  // the angles, where they go and the change
  side.runtime.registerFunction(0x2086A0u, &recordStepCall<1, 1>);  // the others take the car only
  side.runtime.registerFunction(0x203398u, &recordStepCall<2, 1>);
  side.runtime.registerFunction(0x20C358u, &recordStepCall<3, 1>);
  side.runtime.registerFunction(0x2078C8u, &recordStepCall<4, 1>);
  side.runtime.registerFunction(0x20A0B8u, &recordStepCall<5, 1>);
  for (std::uint32_t word = 0; word < 6 * 4; ++word) side.mem.write32(kStepLog + 4 * word, 0);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7D68, f32_bits(0.001f));
  static const float highs[] = {0.05f, 0.1f, 0.2f}, lows[] = {-0.05f, -0.1f, -0.2f}, steps[] = {0.01f, 0.05f};
  for (std::int32_t lane = 0; lane < 3; ++lane) {
    const std::int32_t at = -0x7D98 + 0x10 * lane;
    setGlobal(side, at, f32_bits(highs[rng.below(3)]));
    setGlobal(side, at + 4, f32_bits(steps[rng.below(2)]));
    setGlobal(side, at + 8, f32_bits(lows[rng.below(3)]));
    setGlobal(side, at + 12, f32_bits(steps[rng.below(2)]));
  }
  setGlobal(side, -0x7D64, f32_bits(1.0f + 0.1f * static_cast<float>(rng.below(6))));
  setGlobal(side, -0x7D60, f32_bits(-1.0f - 0.1f * static_cast<float>(rng.below(6))));
  setGlobal(side, -0x7D5C, f32_bits(0.5f * static_cast<float>(1 + rng.below(4))));
  setGlobal(side, -0x7D58, f32_bits(rng.coin() ? 3.6f : 100.0f));
  for (const std::uint32_t at : {0x20u, 0x24u, 0x28u}) side.mem.write32(kCar + at, f32_bits(3.0f * (static_cast<float>(rng.below(2001)) - 1000.0f) / 1000.0f));
  side.mem.write32(0x1DC0140u, rng.below(4));
}
// The cell of the course round a point (0x20A270): a ring of eight nodes running along minus x, ten apart, each with six lane points across
// the road (offsets in hundredths, edge marks and kinds in the flags), the view matrix a translation that puts a car somewhere over or beside
// the ring at the origin, a start node near its cell, and the scales and threshold.
void roadCellFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kCar);
  const std::uint32_t nodes = kWindow + 0x400u;
  setGlobal(side, -0x591C, nodes);
  setGlobal(side, -0x592C, 8);
  setGlobal(side, -0x7B54, f32_bits(0.01f));
  setGlobal(side, -0x7B50, f32_bits(rng.coin() ? 0.0f : 0.001f));
  setGlobal(side, -0x7B4C, f32_bits(0.01f));
  for (std::uint32_t k = 0; k < 8; ++k) {
    const std::uint32_t at = nodes + 0x40u * k;
    side.mem.write32(at, f32_bits(-10.0f * static_cast<float>(k)));
    side.mem.write32(at + 4, f32_bits(0.0f));
    side.mem.write32(at + 8, f32_bits(0.01f * static_cast<float>(rng.below(100))));
    for (std::uint32_t row = 0; row < 6; ++row) {
      const std::uint32_t x = (rng.below(100) - 50u) & 0xFFFFu, y = static_cast<std::uint32_t>(-250 + 100 * static_cast<int>(row) + static_cast<int>(rng.below(41)) - 20) & 0xFFFFu;
      const std::uint32_t z = rng.below(100), flags = (rng.below(4) == 0 ? 0x8000u : 0u) | rng.below(16);
      side.mem.write32(at + 0x10u + 8u * row, x | y << 16);
      side.mem.write32(at + 0x14u + 8u * row, z | flags << 16);
    }
  }
  const std::uint32_t cell = rng.below(8);
  const float x = -10.0f * (static_cast<float>(cell) + static_cast<float>(rng.below(1000)) / 1000.0f);
  const float y = static_cast<float>(rng.below(7000)) / 1000.0f - 3.5f;
  const float rows[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-x, -y, 0.01f * static_cast<float>(rng.below(50)), 1}};
  for (std::uint32_t row = 0; row < 4; ++row)
    for (std::uint32_t lane = 0; lane < 4; ++lane) side.mem.write32(kCar + 0x10u * row + 4 * lane, f32_bits(rows[row][lane]));
  // The start node is within four of the car's cell, and now and then minus one (the node before the table is the window's noise): a cell
  // found at a negative node counts as none, as the original's test of the word says.
  side.mem.write32(kCar + 0xB0u, rng.below(16) == 0 ? 0xFFFFFFFFu : (cell + 8u + rng.below(9) - 4u) % 8u);
}
// The forces on a car's body (0x202708): a car whose floats are small (the torque is rounded to thousandths, whose integers must not
// saturate), its frames, wheels (contacts, kinds, forces), the two cars it lists (one in the window, one outside it, which the work record and
// the car fill), the world's words, the constants, the table of surface kinds, and the pad records the landing state may set a byte in (the
// extra region). The atan table is the game's data.
void bodyForcesFixup(Side& side, Rng& rng) {
  prepareAtanData(side);
  writeAngleConstants(side);  // the angle difference (0x211C68) reads the game's pi and 2 pi
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 5, rng.coin() ? 0u : 1u);
  const auto small = [&](float reach) { return reach * (static_cast<float>(rng.below(2001)) - 1000.0f) / 1000.0f; };
  const auto put = [&](std::uint32_t at, float value) { side.mem.write32(at, f32_bits(value)); };
  const auto putVector = [&](std::uint32_t at, float reach) { for (std::uint32_t lane = 0; lane < 4; ++lane) put(at + 4 * lane, small(reach)); };
  const auto pick = [&](std::initializer_list<float> values) { return *(values.begin() + rng.below(static_cast<std::uint32_t>(values.size()))); };
  for (const std::uint32_t at : {0x2B0u, 0x2F0u, 0x3E0u, 0x420u}) for (std::uint32_t row = 0; row < 4; ++row) putVector(kCar + at + 0x10u * row, 1.0f);
  for (const std::uint32_t at : {0x10u, 0x30u, 0xD0u, 0xE0u, 0xF0u, 0x110u, 0x150u, 0x190u, 0x340u, 0xC80u, 0xD80u}) putVector(kCar + at, 1.5f);
  // The work record (4 KiB) clear of the car (window + 0x2000, 0xEE0 bytes), a departure from 7.8 (the case used to leave it inside the car's second
  // matrix, at +0x2D8, which the stage refuses: 7.5); the time step at gp - 0x590C still falls inside the car's second matrix (+0x2F4) and is written
  // after it, so that lane of the matrix is always 1/60.
  setGlobal(side, -0x5928, kWindow + 0x3000u);
  for (std::uint32_t wheel = 0; wheel < 4; ++wheel) {
    const std::uint32_t record = kCar + 0x4C0u + 0x1E0u * wheel;
    putVector(record + 0x30u, 1.5f);
    putVector(record + 0xA0u, 1.0f);
    side.mem.write32(record + 0xB0u, rng.coin() ? 1u : 0u);
    side.mem.write32(record + 0xB4u, static_cast<std::uint32_t>(static_cast<std::int32_t>(pick({-1.0f, 0.0f, 1.0f, 2.0f, 5.0f, 16.0f}))));
  }
  for (std::uint32_t kind = 0; kind < 16; ++kind) put(0x2E22D0u + 4 * kind, small(2.0f));
  put(kCar + 0xC6Cu, pick({0.5f, 1.0f, 2.0f}));
  put(kCar + 0xCA8u, pick({0.0f, 0.5f, 5.0f, 9.5f, 10.0f, 12.0f, 40.0f, -3.0f}));
  put(kCar + 0xF8u, pick({-8.0f, -3.0f, -0.5f, 0.0f, 0.3f, 4.0f}));
  put(kCar + 0x394u, pick({0.0f, 0.0f, 0.4f, -2.0f}));
  put(kCar + 0xC90u, pick({0.5f, 1.0f, 3.0f}));
  put(kCar + 0xC98u, pick({0.5f, 1.0f, 3.0f}));
  side.mem.write32(kCar + 0xC44u, rng.below(6));
  side.mem.write32(kCar + 0xC54u, (static_cast<std::uint32_t>(static_cast<std::int32_t>(pick({-1.0f, 0.0f, 1.0f, 5.0f, 30.0f}))) & 0xFFFFu) << 16 | rng.below(6));
  side.mem.write32(kCar + 0x1B0u, rng.coin() ? 0u : 1u);
  side.mem.write32(kCar + 0x1B4u, rng.below(4));
  side.mem.write32(kCar + 0x4B4u, rng.coin() ? 0x11u : rng.below(4));
  const std::uint32_t lap = rng.below(3);
  side.mem.write32(kCar + 0x1E0u, lap);
  side.mem.write32(kCar + 0x1E4u, (rng.coin() ? 0u : 1u + rng.below(100)) << 16 | (rng.coin() ? lap : rng.below(3)));
  const std::uint32_t others[2] = {kWindow + 0x100u, 0x1F00000u};  // read only; the second outside the window, which is full
  for (const std::uint32_t other : others) {
    putVector(other + 0x10u, 3.0f);
    put(other + 0xCA8u, pick({2.0f, 20.0f, 60.0f, 90.0f}));  // not zero: 0 / 0 is a rule event of the PS2 float, counted by V1
    put(other + 0x4A0u, small(3.0f));
    side.mem.write32(other + 0x1F4u, 0x10000u + 0x40u * rng.below(200));
  }
  for (std::uint32_t k = 0; k < 2; ++k) side.mem.write32(kCar + 0xD98u + 4 * k, rng.below(3) == 0 ? 0u : others[rng.below(2)]);
  side.mem.write32(0x1DBFCE0u + 0x38u, others[0]);
  side.mem.write32(0x1DBFCE0u + 0x3Cu, others[1]);
  side.mem.write32(0x1DBFCE0u + 0x10u, rng.below(3));
  side.mem.write32(0x1DBFCE0u + 0x368u, rng.coin() ? 0u : 1u);
  put(0x1DBFCE0u + 0x36Cu, pick({0.5f, 1.0f, 2.0f}));
  side.mem.write32(0x1DC0130u + 0xCu, rng.below(500));
  side.mem.write32(0x1DC0130u + 0x10u, rng.below(7));
  const float constants[][2] = {{-0x7DDC, 3.14159274f}, {-0x7DD8, 6.28318548f}, {-0x7DD0, -3.14159274f}, {-0x7DCC, 0.5f}, {-0x7DC8, 100.0f},
                                {-0x7DC4, 2.0f}, {-0x7DC0, 0.01f}, {-0x7DBC, 0.5f}, {-0x7DB8, 0.3f}, {-0x7DB4, 0.5f}, {-0x7DB0, 1.0f},
                                {-0x7DAC, -0.5f}, {-0x7DA8, 0.25f}, {-0x7DA4, 0.001f}, {-0x7DA0, 0.9f}, {-0x7D9C, 0.8f}, {-0x590C, 1.0f / 60.0f}};
  for (const auto& constant : constants) setGlobal(side, static_cast<std::int32_t>(constant[0]), f32_bits(constant[1]));
  setGlobal(side, -0x7DD4, f32_bits(pick({0.5f, 1.0f, 2.0f})));
}
void kernelSinFixup(Side& side, Rng& rng) { SET_GPR_U32(&side.ctx, 4, rng.below(2)); }  // iy: 0 or 1
// The reduction by pi/2 reads a table of the game (static data, taken from the port's copy; V1 checks that copy against the
// snapshot) and, for sine and cosine, calls the kernels.
void remPio2Fixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kPointee);  // where the two floats of the remainder go
  writeReductionTable(side);
  writeLongReductionTables(side);  // above 201 radians the reduction calls the long one
  (void)rng;
}

// The exponent n of a power of two to scale x by (0x2CEEC0): for an x of moderate size one that keeps the result a normal number (the original's
// float unit has no denormals and saturates: events of the float rules, which only wide and full inputs may reach); otherwise also the edges of
// the original's branches (a subnormal result, a result beyond the range, the shifts of 50,000 and a sum that wraps).
void scaleFixup(Side& side, Rng& rng) {
  const std::int32_t exponent = static_cast<std::int32_t>((f32_bits(side.ctx.f[12]) >> 23) & 0xFFu);
  const auto between = [&](std::int32_t low, std::int32_t high) { return low + static_cast<std::int32_t>(rng.below(static_cast<std::uint32_t>(high - low + 1))); };
  std::int32_t n = 0;
  const bool normal = 0 < exponent && exponent < 255;
  const bool settled = side.domain == Domain::Moderate || (normal && rng.below(2) == 0);
  if (settled) {
    n = normal ? between(1 - exponent, 254 - exponent) : 0;
  } else {
    static const std::int32_t edges[] = {0, 1, -1, 24, -24, 25, -25, 26, 50000, -50000, 50001, -50001, 0x7FFFFFF0, -0x7FFFFFF0, 127, -127};
    n = rng.below(3) == 0 ? static_cast<std::int32_t>(rng.u32()) : edges[rng.below(static_cast<std::uint32_t>(std::size(edges)))] + (normal ? -exponent * static_cast<std::int32_t>(rng.below(2)) : 0);
  }
  SET_GPR_U32(&side.ctx, 4, static_cast<std::uint32_t>(n));
}

// The long reduction by pi/2 (0x2CDC30): up to three pieces of an argument (what the caller makes of a float above 201 radians: a whole byte of
// 128 to 255, a second whole byte and a third piece below 256, which in the caller is a whole number too and here is also given a fraction), the
// shift e0 (the caller's goes from 0 to 120; below 0 the remainder is split in two digits, a path the caller never takes), the precision and the
// tables at the addresses the code loads them from. The inputs are the same in every domain: a piece of 24 bits or a shift outside what a float
// gives makes the generated function loop, and nothing else can differ (the arithmetic has no overflow here).
void longReductionFixup(Side& side, Rng& rng) {
  writeLongReductionTables(side);
  const std::uint32_t pieces = rng.below(4) == 0 ? 1 + rng.below(3) : 3;
  for (std::uint32_t i = 0; i < 3; ++i) {
    float value = i == 0 ? static_cast<float>(128 + rng.below(128)) : static_cast<float>(rng.u32() & 0xFFu);
    if (i == 2 && rng.coin()) value += static_cast<float>(rng.u32() & 0xFFFFFFu) / 16777216.0f;
    if (i != 0 && rng.below(8) == 0) value = 0.0f;
    side.mem.write32(kRecord + 4 * i, f32_bits(value));
  }
  const bool belowZero = rng.below(6) == 0;
  const std::int32_t e0 = belowZero ? -static_cast<std::int32_t>(rng.below(40)) : static_cast<std::int32_t>(rng.below(121));
  const std::uint32_t precision = rng.below(5) == 0 ? rng.below(2) : 2u;
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee);
  SET_GPR_U32(&side.ctx, 6, static_cast<std::uint32_t>(e0));
  SET_GPR_U32(&side.ctx, 7, pieces);
  SET_GPR_U32(&side.ctx, 8, precision);
  SET_GPR_U32(&side.ctx, 9, kTwoOverPiTable);
}

// The work record the contact functions write and nothing reads (uncompared_scratch.h, register row D33), at the window's work record of each fixup: the port keeps none.
constexpr MaskedRange kQuadOverlapUncompared[] = {{kWindow + 0x3000u, kUncomparedScratchBytes}};
constexpr MaskedRange kCarContactUncompared[] = {{kWindow + 0x100u, kUncomparedScratchBytes}};

// The words of the work record that the body's functions write and nothing reads, which the port's stages no longer keep (docs/behaviour/scratch-census.md,
// register rows D19 and D33): each case masks the words the original's function writes, at its fixup's work record (the window's: every case points the global at gp - 0x5928 into the
// window). The words the functions pass between each other inside a stage (the change at +0xB0, the search record at +0x280) are
// not masked: the thunks put them in the guest's memory and both sides must agree on them.
constexpr std::uint32_t kAttitudeWork = kWindow + 0x1000u, kLateralWork = kWindow + 0x1400u, kBodyWork = kWindow + 0x3000u;
// The contact with the edge of the course (0x20B850) keeps its own lanes from +0x9D0 of the work record at window + 0x1000 (0xC4 bytes).
constexpr MaskedRange kBoundaryContactUncompared[] = {{kWindow + 0x1000u + 0x9D0u, 0xC4}};
constexpr MaskedRange kAimUncompared[] = {{kAttitudeWork + 0xE0u, 0x10}, {kAttitudeWork + 0x130u, 0x40}};
constexpr MaskedRange kCarAttitudeUncompared[] = {{kAttitudeWork + 0x30u, 0x10}};
constexpr MaskedRange kLateralPushUncompared[] = {{kLateralWork + 0x40u, 0x10}, {kLateralWork + 0x130u, 0x40}, {kLateralWork + 0x238u, 8}};
constexpr MaskedRange kCorneringUncompared[] = {{kAttitudeWork + 0x40u, 0x10}, {kAttitudeWork + 0x130u, 0x40}, {kAttitudeWork + 0x238u, 0x14}};
constexpr MaskedRange kOrientationUncompared[] = {{kBodyWork + 0x70u, 0x40}, {kBodyWork + 0xE0u, 0x10}, {kBodyWork + 0x130u, 0x80}};
constexpr MaskedRange kWheelSpreadUncompared[] = {
    {kBodyWork + 0x10u, 0x10}, {kBodyWork + 0x30u, 0x10}, {kBodyWork + 0x130u, 0x40}, {kBodyWork + 0x230u, 0x50}};
constexpr MaskedRange kBodyStepUncompared[] = {{kBodyWork + 0x30u, 0x20}, {kBodyWork + 0xF0u, 0x10}, {kBodyWork + 0x230u, 4}};
constexpr MaskedRange kBodyForcesUncompared[] = {{kBodyWork, 0x40}, {kBodyWork + 0xF0u, 0x10}, {kBodyWork + 0x130u, 0x40}, {kBodyWork + 0x230u, 0x30}};
constexpr MaskedRange kViewPlacementUncompared[] = {{kAttitudeWork + 0x70u, 0x10}, {kAttitudeWork + 0x130u, 0x40}, {kAttitudeWork + 0x270u, 4}};
constexpr MaskedRange kWheelsGroundUncompared[] = {
    {kAttitudeWork + 0x70u, 0x10},  {kAttitudeWork + 0x130u, 0x40},  {kAttitudeWork + 0x230u, 8},  {kAttitudeWork + 0x270u, 4},
    {kAttitudeWork + 0x2C0u, 0x10}, {kAttitudeWork + 0x360u, 0x40}, {kAttitudeWork + 0x420u, 0x20}};

}  // namespace

void angleConstantsFixup(Side& side) { writeAngleConstants(side); }
void nodeAimCarFixup(Side& side, Rng& rng) { nodeAimFixup(side, rng); }

bool vectorShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x2ca220: case 0x2ca298: case 0x2ca438: case 0x2ca450: case 0x2ca468: case 0x2ca498:
      *shape = {3, 0, 0, false, nullptr, 0}; return true;
    case 0x2ca2e0: case 0x2ca4c8: case 0x2ca4d8:
      *shape = {2, 0, 0, false, nullptr, 0}; return true;
    case 0x2ca480:
      *shape = {2, 1, 0, false, nullptr, 0}; return true;
    case 0x20abc0: case 0x207438:
      *shape = {.fixup = &attitudeFixup, .moderate_span = 6, .masked = kAimUncompared, .masked_count = std::size(kAimUncompared)}; return true;
    case 0x204a80:
      *shape = {.fixup = &lateralPushFixup, .moderate_span = 4, .masked = kLateralPushUncompared, .masked_count = std::size(kLateralPushUncompared)}; return true;
    case 0x20bdc8:
      *shape = {.fixup = &segmentCoordinatesFixup, .moderate_span = 4}; return true;
    case 0x20bfb0:
      *shape = {.fixup = &carTrackKeyFixup, .moderate_span = 4}; return true;
    case 0x20e8f0:
      *shape = {.fixup = &segmentSearchFixup, .moderate_span = 4, .result_gprs = 1u << 2, .span_in_every_domain = true}; return true;
    case 0x20ca88:
      *shape = {.fixup = &quadOverlapFixup, .moderate_span = 4, .result_gprs = 1u << 2, .masked = kQuadOverlapUncompared, .masked_count = std::size(kQuadOverlapUncompared)}; return true;
    case 0x20e300:
      *shape = {.result_float_registers = 1u << 0, .fixup = &roadLaneFixup, .moderate_span = 4}; return true;
    case 0x20d028:
      *shape = {.fixup = &carContactFixup, .moderate_span = 4, .regions = {{{kContactCars, kContactCarBytes}}}, .masked = kCarContactUncompared, .masked_count = std::size(kCarContactUncompared)}; return true;
    case 0x20b850:
      *shape = {.fixup = &boundaryContactFixup, .moderate_span = 4, .span_in_every_domain = true, .masked = kBoundaryContactUncompared, .masked_count = std::size(kBoundaryContactUncompared)}; return true;
    case 0x20b4f8:
      *shape = {.fixup = &segmentFrameFixup, .moderate_span = 4, .span_in_every_domain = true}; return true;
    case 0x20ad90:
      *shape = {.fixup = &scratchRecordFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}}; return true;
    case 0x20ad40:
      *shape = {.fixup = &scratchSetupFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}}; return true;
    case 0x203a80:
      *shape = {.fixup = &roadAlignmentFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}}; return true;
    case 0x208308:
      *shape = {.fixup = &viewPlacementFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}, .masked = kViewPlacementUncompared, .masked_count = std::size(kViewPlacementUncompared)}; return true;
    case 0x2086a0:
      *shape = {.fixup = &wheelsGroundFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}, .masked = kWheelsGroundUncompared, .masked_count = std::size(kWheelsGroundUncompared)}; return true;
    case 0x207570:
      *shape = {.fixup = &orientationFixup, .moderate_span = 4, .span_in_every_domain = true, .masked = kOrientationUncompared, .masked_count = std::size(kOrientationUncompared)}; return true;
    case 0x202708:
      *shape = {.fixup = &bodyForcesFixup, .moderate_span = 4, .regions = {{{0x1E36810, 0x240}}}, .masked = kBodyForcesUncompared, .masked_count = std::size(kBodyForcesUncompared)}; return true;
    case 0x20a270:
      *shape = {.result_float_registers = 1u << 0, .fixup = &roadCellFixup, .moderate_span = 4, .span_in_every_domain = true}; return true;
    case 0x203560:
      *shape = {.fixup = &bodyStepFixup, .moderate_span = 4, .span_in_every_domain = true, .masked = kBodyStepUncompared, .masked_count = std::size(kBodyStepUncompared)}; return true;
    case 0x207f38:
      *shape = {.fixup = &wheelSpreadFixup, .moderate_span = 4, .span_in_every_domain = true, .masked = kWheelSpreadUncompared, .masked_count = std::size(kWheelSpreadUncompared)}; return true;
    case 0x20add0:
      *shape = {.float_arguments = 2, .fixup = &segmentLocateFixup, .moderate_span = 4, .result_gprs = 1u << 2}; return true;
    case 0x20afb0:
      *shape = {.pointer_arguments = 1, .fixup = &segmentLocateFixup, .moderate_span = 4, .result_gprs = 1u << 2}; return true;
    case 0x20ace8:
      *shape = {.fixup = &locateGlueFixup, .moderate_span = 4, .regions = {{kScratchpad}}}; return true;
    case 0x20c358:
      *shape = {.fixup = &segmentChangeFixup, .moderate_span = 4, .span_in_every_domain = true}; return true;
    case 0x2020b8:
      *shape = {.fixup = &slopeFrameFixup, .moderate_span = 4, .span_in_every_domain = true}; return true;
    case 0x2023e0:
      *shape = {.fixup = &corneringFixup, .moderate_span = 4, .span_in_every_domain = true, .masked = kCorneringUncompared, .masked_count = std::size(kCorneringUncompared)}; return true;
    case 0x204728:
      *shape = {.result_float_registers = 1u << 0, .fixup = &aimAheadFixup, .moderate_span = 4, .span_in_every_domain = true}; return true;
    case 0x211060:
      *shape = {.result_float_registers = 1u << 0, .fixup = &nodeAimFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{kScratchpad}}}; return true;
    case 0x211388:
      *shape = {.fixup = &autopilotFixup, .moderate_span = 4, .span_in_every_domain = true, .regions = {{{0x1DC0BC0u, 16}, kScratchpad}}}; return true;
    case 0x211778:
      *shape = {.v1_only_reason = "the generated function runs eight callees whose records need one coherent car and world; the 22 windows check it (2,200 calls)"};
      return true;
    case 0x2045e8: case 0x204488: case 0x204520: case 0x207268:
      *shape = {.v1_only_reason = "the generated function runs the whole per-car update (up to thirty callees on one coherent car, course and pad world); the 22 windows check it"};
      return true;
    case 0x207060:
      *shape = {.fixup = &followAimFixup, .moderate_span = 4}; return true;
    case 0x203398:
      *shape = {.fixup = &carAttitudeFixup, .moderate_span = 6, .masked = kCarAttitudeUncompared, .masked_count = std::size(kCarAttitudeUncompared)}; return true;
    case 0x2ca540:
      *shape = {1, 0, 0, false, nullptr, 0}; return true;
    case 0x211c68:
      *shape = {0, 2, (1u << 0) | (1u << 12), true, nullptr, 0}; return true;
    case 0x2118b8:
      *shape = {0, 2, 1u << 0, false, &atan2TableFixup, 0}; return true;
    case 0x2caf40:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0, .fixup = &atanFixup}; return true;
    case 0x2cd298: case 0x2cbb60:
      *shape = {.float_arguments = 2, .result_float_registers = 1u << 0, .fixup = &atanFixup}; return true;
    case 0x2ca5e0: case 0x2ca680: case 0x2ca720:
      *shape = {0, 1, 0, false, &rotationFixup, 2}; return true;
    case 0x2ce4e0:
      *shape = {.float_arguments = 2, .result_float_registers = 1u << 0, .fixup = &kernelSinFixup, .moderate_span = 6,
                .span_in_every_domain = true, .violations_beyond_moderate = true};
      return true;
    case 0x2cdaa8:
      *shape = {.float_arguments = 2, .result_float_registers = 1u << 0, .moderate_span = 6, .span_in_every_domain = true,
                .violations_beyond_moderate = true};
      return true;
    case 0x2cd580:
      *shape = {.float_arguments = 1, .fixup = &remPio2Fixup, .moderate_span = 40, .result_gprs = 1u << 2};
      return true;
    case 0x2cb3d8: case 0x2cb1e8:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0, .fixup = &remPio2Fixup, .moderate_span = 40};
      return true;
    case 0x2d2c40:
      *shape = {.float_arguments = 1, .result_gprs = 1u << 2}; return true;
    case 0x2cb2d0: case 0x2cb2f0:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0}; return true;
    case 0x2cf558:
      *shape = {.float_arguments = 2, .result_float_registers = 1u << 0}; return true;
    case 0x2ceec0:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0, .fixup = &scaleFixup}; return true;
    case 0x2cdc30:
      *shape = {.fixup = &longReductionFixup, .result_gprs = 1u << 2}; return true;
    case 0x2ca530:
      *shape = {.pointer_arguments = 2}; return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case
