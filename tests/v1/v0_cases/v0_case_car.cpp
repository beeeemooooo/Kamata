// V0 cases of the ports of the per-car kernels: wheels, steering, over-rev, pad output, engine, gearbox, course point: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"

#include "thunks/spec_layout.h"

namespace kamata::v1::v0case {

namespace {

// The four kernels read a record at kRecord and the game's globals through gp.
void recordInA1(Side& side, Rng&) { SET_GPR_U32(&side.ctx, 5, kRecord); }
void recordInA0(Side& side, Rng&) { SET_GPR_U32(&side.ctx, 4, kRecord); }

// The pad rumble (0x204018, first entry): the car and a player index, the world's mode and gate words and the block word the pad request (0x203F78) reads, the
// limits at gp - 0x7D24 .. gp - 0x7D1C, the wheels' +0x1AC values, and the words that ask the pad for a channel (the halfword [0x1E6], [0xE08]).
// The pad records are the extra region the children (0x20F4C8, 0x203F78) write.
void rumbleFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 5, rng.below(4));
  side.mem.write32(0x1DC0140u, rng.below(8) == 0 ? rng.below(6) : 2 + rng.below(2));
  side.mem.write32(0x1DC0BD0u, rng.below(8) == 0 ? 5 + rng.below(3) : rng.below(5));
  side.mem.write32(0x1DC0BD8u, rng.below(3));
  static const float engage[] = {0.2f, 0.5f, 1.0f}, offset[] = {0.0f, 0.1f, 0.3f}, cap[] = {0.5f, 1.0f, 2.0f};
  setGlobal(side, -0x7D24, f32_bits(engage[rng.below(3)]));
  setGlobal(side, -0x7D20, f32_bits(offset[rng.below(3)]));
  setGlobal(side, -0x7D1C, f32_bits(cap[rng.below(3)]));
  for (const std::uint32_t at : {0x66Cu, 0x84Cu, 0xA2Cu, 0xC0Cu})
    side.mem.write32(kCar + at, f32_bits(static_cast<float>(rng.below(3000)) / 1000.0f - 2.0f));
  side.mem.write32(kCar + 0x1E4u, (rng.coin() ? 0u : 1u + rng.below(0x7FFF)) << 16 | rng.below(0x10000));
  side.mem.write32(kCar + 0xE08u, rng.coin() ? 0u : 1u + rng.below(100));
  side.mem.write32(kCar + 0xE14u, rng.below(300));
}
// 0x2A0A50, which the countdown asks for a sound with: recorded on both sides (its own case is the sound group's).
constexpr std::uint32_t kBeepLog = kWindow + 0x3F00u;
void recordBeep(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  runtime->guestStore<std::uint32_t>(rdram, kBeepLog, 1);
  for (unsigned n = 0; n < 3; ++n) runtime->guestStore<std::uint32_t>(rdram, kBeepLog + 4 + 4 * n, GPR_U32(ctx, 4 + n));
  ctx->pc = GPR_U32(ctx, 31);
}
// The countdown (0x204018's second entry, 0x204170): the car with its slot index, the pointer table 0x255E68 stores through, the state words
// (0x01DBFCE0 and the course's word +0x10, the world's count +0x8E4, mode +0x10 and block +0xAA8), the car's halfword and word, and slots
// that land on the beep's phase (299 into 600 before the one more it counts).
void countdownFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kCar);
  side.runtime.registerFunction(0x2A0A50u, &recordBeep);
  for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(kBeepLog + 4 * i, 0);
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(kGlobals - 0x5650u + 4 * i, kWindow + 0x100u + 0x100u * i);
  side.mem.write32(kCar + 0xE1Cu, rng.below(8));
  side.mem.write32(kCar + 0x1B4u, rng.below(3));  // the variant indexes the run of the two players' slots and the beep flag; the stage refuses one beyond it
  static const std::uint32_t modes[] = {0, 1, 2, 3, 4, 5, 6, 8};  // the words a writer produces (core/race_mode.h): the port refuses 7 and the rest
  side.mem.write32(0x1DBFCE0u, modes[rng.below(8)]);
  side.mem.write32(0x1DBFCF0u, rng.below(3));
  side.mem.write32(0x1DC0A14u, rng.below(5) == 0 ? rng.below(2) : 1 + rng.below(3));
  side.mem.write32(0x1DC0140u, rng.below(6) < 3 ? 3 : rng.below(6));
  side.mem.write32(0x1DC0BD8u, rng.below(5) == 0 ? 1 : 0);
  const std::uint32_t word = rng.below(3);
  side.mem.write32(kCar + 0x1E0u, word);
  side.mem.write32(kCar + 0x1E4u, rng.coin() ? word : rng.below(3));
  static const std::int32_t slots[] = {299, 899, 1499, 0, 298, -301, -901, 600, 299 + 6000};
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(0x1DC0B34u + 4 * i, static_cast<std::uint32_t>(slots[rng.below(9)]));
  side.mem.write32(0x1DC0B3Cu, rng.coin() ? 0u : 1u);
}
void forceRatioFixup(Side& side, Rng&) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE4u, kPointee);
}
void bucketTableFixup(Side& side, Rng&) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  side.mem.write32(kRecord + 0xCE8u, kPointee);
}
void brakeForceFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xC44u, rng.below(2));        // the flag
  side.mem.write32(kRecord + 0xCE8u, kPointee + 0x200u);   // the record whose [0xB0] is the base
  side.mem.write32(kPointee, rng.u32());                    // the pad word
  setGlobal(side, -0x7AA0, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));
}
void courseAngleFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 1 + rng.below(8);
  SET_GPR_U32(&side.ctx, 4, rng.below(count));
  setGlobal(side, -0x5920, kPointee);                 // the course nodes
  setGlobal(side, -0x592C, count);
  const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) {
    setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), pi_words[i]);  // read by the angle difference it calls
    setGlobal(side, -0x7B34 + 4 * static_cast<std::int32_t>(i), pi_words[i]);  // pi, 2 pi, -pi, 2 pi to wrap the result
  }
}
void wheelTravelFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);             // the car
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x2000u);   // its wheel
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  static const float steps[] = {1.0f / 60.0f, 1.0f / 30.0f, 0.01f, 0.05f};
  setGlobal(side, -0x590C, f32_bits(steps[rng.below(4)]));
  const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), pi_words[i]);
}
// The steering response: the car, the pad byte (zero a quarter of the time), the time step. The modes 0 and 1 jump into the
// middle of another function, so the mode is a plain one here; the jump is the thunk's two lines and V1 covers it.
void steeringFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xE20u, 2 + rng.below(4));
  side.mem.write32(kPointee, (rng.u32() & ~0xFFu) | (rng.below(4) == 0 ? 0u : rng.below(256)));
  static const float steps[] = {1.0f / 60.0f, 1.0f / 30.0f, 0.01f, 0.05f};
  setGlobal(side, -0x590C, f32_bits(steps[rng.below(4)]));
  // A quarter of the cases hold the steering value (+0xD70) just above the smallest normal float, either sign: with no input the product by dt * 12 is then a denormal, which the
  // original's unit flushes to a zero of the same sign and the port's one designed flush (D144, arithmetic.md 6.12) does too.
  if (rng.below(4) == 0) side.mem.write32(kRecord + 0xD70u, (rng.coin() ? 0x80000000u : 0u) | (0x00800000u + (rng.u32() & 0x00FFFFFFu)));
}
// The over-rev countdown (first entry of 0x211500): the car, its engine data, the game mode (2 half of the time).
void overRevFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE8u, kPointee);
  side.mem.write32(0x1DC0140u, rng.coin() ? 2u : rng.below(6));
  static const float steps[] = {1.0f / 60.0f, 1.0f / 30.0f, 0.01f, 0.05f};
  setGlobal(side, -0x590C, f32_bits(steps[rng.below(4)]));
  side.mem.write32(kPointee + 0x90u, f32_bits(500.0f + 3000.0f * static_cast<float>(rng.below(4))));  // the ceiling
  side.mem.write32(kRecord + 0xD10u, f32_bits(500.0f + 700.0f * static_cast<float>(rng.below(12))));  // the revs
  side.mem.write32(kRecord + 0xD50u, rng.coin() ? 0u : f32_bits(0.001f * static_cast<float>(1 + rng.below(3000))));
  side.mem.write32(kRecord + 0xD4C, f32_bits(0.5f * static_cast<float>(1 + rng.below(8))));
  side.mem.write32(kRecord + 0xD54u, f32_bits((rng.coin() ? 1.0f : -1.0f) * 0.5f * static_cast<float>(rng.below(4))));  // the cancel flag
}
// The pad vibration (second entry of 0x211500): the car, its player, the pad it points at, the game's flags and weights.
void padVibrationFixup(Side& side, Rng& rng) {
  const std::uint32_t player = rng.below(4);
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, player);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xE20u, rng.below(4));
  side.mem.write32(0x1DC0BC0u + 4 * player, kPointee + 0x10u * player);
  side.mem.write32(0x1DC0BD8u, rng.below(4) == 0 ? 1u : 0u);
  side.mem.write32(0x1DC0140u, rng.below(6));
  static const float weights[] = {0.5f, 1.0f, 2.0f, 3.14f, 10.0f, 50.0f};
  setGlobal(side, -0x7A90, f32_bits(weights[rng.below(6)]));
  setGlobal(side, -0x7A8C, f32_bits(weights[rng.below(6)]));
  static const float thresholds[] = {-1.0f, 0.5f, 5.0f, 50.0f, 1000.0f};
  setGlobal(side, -0x7A88, f32_bits(thresholds[rng.below(5)]));
  side.mem.write32(kRecord + 0xCA8u, f32_bits(rng.coin() ? 0.0f : static_cast<float>(rng.below(100))));
  if (rng.coin()) side.mem.write32(kRecord + 0x3D8u, 0u);
  side.mem.write32(kRecord + 0xD78u, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(300)) - 150));
  side.mem.write32(kPointee + 0x10u * player, rng.u32());  // the pad's first byte
}
void padOutputFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_U32(&side.ctx, 6, rng.u32());
}
// The engine: the car, its engine data (the torque curve at +4, the gear ratios at +0x54, the scalars above), the game's constants.
void engineFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE8u, kPointee);
  side.mem.write32(kRecord + 0xCF8u, rng.below(8));  // the gear
  side.mem.write32(kRecord + 0x3DCu, rng.below(2));  // driven
  side.mem.write32(0x1DC0140u, rng.below(4));
  for (std::int32_t offset = -0x7A0C; offset <= -0x79D4; offset += 4) setGlobal(side, offset, moderateBits(rng, 3));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(kPointee + 0x7Cu + 4 * i, moderateBits(rng, 6));  // redline, idle, scales
  side.mem.write32(kPointee + 0x7Cu, f32_bits(4000.0f + 100.0f * static_cast<float>(rng.below(60))));  // a redline above the idle
  side.mem.write32(kPointee + 0x80u, f32_bits(500.0f + 50.0f * static_cast<float>(rng.below(10))));
  side.mem.write32(kRecord + 0xD10u, f32_bits(100.0f * static_cast<float>(rng.below(70))));  // revs: below, in and above the range
}
// The gearbox: the car, its engine data (gear tables, torque curve), the pad word, the game's constants and a state that reaches
// every branch (a shift in progress or not, manual or automatic, gears at the ends of the range).
void gearboxFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee + 0x300u);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE8u, kPointee);
  side.mem.write32(kRecord + 0xCECu, rng.below(4) == 0 ? 1u : 0u);
  side.mem.write32(kRecord + 0xCF0u, rng.below(3) == 0 ? rng.below(4) : 0u);
  side.mem.write32(kRecord + 0xCF4u, rng.below(15));
  side.mem.write32(kRecord + 0xCF8u, rng.below(8));
  static const float engagements[] = {-1.0f, 0.0f, 0.5f, 1.0f};
  side.mem.write32(kRecord + 0xCFCu, f32_bits(engagements[rng.below(4)]));
  side.mem.write32(kRecord + 0xC44u, rng.below(3) == 0 ? 4u : rng.below(8));
  side.mem.write32(kPointee + 0x78u, 1 + rng.below(8));  // gear count
  for (std::uint32_t g = 0; g < 8; ++g) side.mem.write32(kPointee + 0x90u + 4 * g, f32_bits(1000.0f + 500.0f * static_cast<float>(rng.below(14))));
  side.mem.write32(kPointee + 0xACu, f32_bits(500.0f + 500.0f * static_cast<float>(rng.below(8))));
  side.mem.write32(kPointee + 0x80u, f32_bits(500.0f + 50.0f * static_cast<float>(rng.below(10))));
  side.mem.write32(kRecord + 0xD10u, f32_bits(500.0f + 500.0f * static_cast<float>(rng.below(14))));
  side.mem.write32(0x1DC0140u, rng.below(4));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  static const float thresholds[] = {-1.0f, 0.0f, 0.5f, 2.0f};
  for (std::int32_t offset : {-0x7A20, -0x7A1C, -0x7A18}) setGlobal(side, offset, f32_bits(thresholds[rng.below(4)]));
  for (std::int32_t offset : {-0x7A14, -0x7A10}) setGlobal(side, offset, f32_bits(0.5f + 0.5f * static_cast<float>(rng.below(4))));
  side.mem.write32(kPointee + 0x300u, rng.u32());  // the pad word (its low half)
  if (rng.coin()) side.mem.write32(kRecord + 0xD38u, f32_bits(static_cast<float>(rng.below(300))));
  if (rng.coin()) side.mem.write32(kRecord + 0xD40u, f32_bits(static_cast<float>(rng.below(300))));
}
// The course point: the table of points (0x40 bytes each), their number, the output vector, and a stack with the unwritten slots zero.
void coursePointFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 1 + rng.below(6);
  setGlobal(side, -0x591C, kPointee);
  setGlobal(side, -0x592C, count);
  SET_GPR_U32(&side.ctx, 4, rng.below(count));
  SET_GPR_U32(&side.ctx, 5, kWindow + 16 * rng.below(8));
  for (std::uint32_t offset = 0; offset < 0x50; offset += 4) side.mem.write32(0x00200000u - 0x50u + offset, 0u);
}
// The pad source: the mode, the pad slots, recording buffers and frame counters (an absolute region, compared as the extra one), the
// live words inside the window (gp is chosen so that they are), and the jump table the original dispatches the mode through.
void padSourceFixup(Side& side, Rng& rng) {
  const std::uint32_t player = rng.below(4);
  SET_GPR_U32(&side.ctx, 4, player);
  SET_GPR_U32(&side.ctx, 28, kWindow + 0x5C00u);
  side.mem.write32(0x1DC0BD0u, rng.below(11));
  side.mem.write32(0x1DC0BDCu, rng.below(100));
  side.mem.write32(0x1DC0BECu, rng.below(100));
  for (std::uint32_t p = 0; p < 4; ++p) side.mem.write32(0x1DC0BF4u + 4 * p, kPointee + 0x400u * p);
  const std::uint32_t table[7] = {0x2160DCu, 0x216164u, 0x216164u, 0x216140u, 0x216140u, 0x216118u, 0x216140u};
  for (unsigned i = 0; i < 7; ++i) side.mem.write32(0x31E710u + 4 * i, table[i]);
}
// The steering tuning (second entry of 0x20A090): the car, its handling record, the speed and lateral values.
void steeringTuningFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE4u, kPointee);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  static const float values[] = {-3.0f, -1.0f, 0.0f, 0.5f, 2.0f, 40.0f};
  side.mem.write32(kRecord + 0xCA8u, f32_bits(values[rng.below(6)]));
  side.mem.write32(kRecord + 0xCA0u, f32_bits(values[rng.below(6)]));
  side.mem.write32(kPointee + 4u, f32_bits(1.0f + static_cast<float>(rng.below(60))));
  side.mem.write32(kPointee + 0xCu, f32_bits(0.5f + static_cast<float>(rng.below(8))));
}
void rampedInputFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE8u + 8u, rng.below(4));  // the mode: 0, 1, 2 or 3
  side.mem.write32(kPointee, rng.u32());                   // the pad word
  setGlobal(side, -0x7AA8, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));  // divisors that are not zero
  setGlobal(side, -0x7AA4, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));
}

// The steering stages the response hands on to (0x20FFA8's entries 0x210860 and 0x210958): the car in a0, the handling record at +0xCE4 and
// (mode 1) the tuning record at +0xE50 in the window's noise, the halfwords that gate the stages (a wheel touching, +0x3D8, and against the
// course edge, +0x1E6), the words (the large flag, the mode and the latch, the wheels down) and the angle constants. The floats are the
// window's noise, which the span keeps clear of zero and overflow.
constexpr std::uint32_t kHandlingRecord = kWindow + 0x3000u;
constexpr std::uint32_t kTuningRecord = kWindow + 0x3400u;
void steeringStageFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kCar);
  angleConstantsFixup(side);
  side.mem.write32(kCar + 0xCE4u, kHandlingRecord);
  side.mem.write32(kCar + 0xE50u, kTuningRecord);
  side.mem.write32(kCar + 0x3D8u, rng.coin() ? 0u : (rng.u32() & 0xFFFF0000u) | (1u + rng.below(0xFFFF)));  // the halfword at +0x3DA is another field
  side.mem.write32(kCar + 0x1E4u, (rng.coin() ? 0u : 1u + rng.below(0xFFFF)) << 16 | rng.below(0x10000));
  side.mem.write32(kCar + 0xD94u, rng.coin() ? 0u : 1u + rng.below(5));
  side.mem.write32(kCar + 0xE20u, rng.below(2));
  side.mem.write32(kCar + 0xE40u, rng.below(2));
  side.mem.write32(kCar + 0xC44u, rng.below(5));
}
// Mode 1 asks the aim at a node of the car (the case of 0x211060 builds the course and the car for it).
void rateDriveFixup(Side& side, Rng& rng) {
  nodeAimCarFixup(side, rng);
  steeringStageFixup(side, rng);
}

}  // namespace

namespace {

// The car build (batch S2, setup-and-seed 12): the car, its model block, up to four specification records and the line-up table sit in the window apart
// from each other and from the data-section words below gp (which start at gp - 0x5BF0). The constants are the game's.
constexpr std::uint32_t kBuiltCar = kWindow + 0x400u, kModelBlock = kWindow + 0x1300u, kSpecTable = kWindow + 0x1380u, kLineUpTable = kWindow + 0x1800u;
constexpr std::uint32_t kSpecRecord = spec_layout::kRecordStride, kSpecData = spec_layout::kDataOffset;
void gameCarConstants(Side& side) {
  setGlobal(side, -0x799C, f32_bits(-0.3f));        // the ride bias
  setGlobal(side, -0x7998, f32_bits(0.1f));         // the limit under which a spread input is a unit
  setGlobal(side, -0x7994, f32_bits(0.35f));        // the rear inset
  setGlobal(side, -0x7990, f32_bits(0.002f));       // the inertia in y and z
  setGlobal(side, -0x798C, f32_bits(0.00125f));     // and in x
  setGlobal(side, -0x7988, f32_bits(9.8f));         // the damper's numerator
  setGlobal(side, -0x7984, f32_bits(0.3f));         // and divisor
  setGlobal(side, -0x7980, f32_bits(9.8f));         // the spring's numerator
  setGlobal(side, -0x797C, 0x3E8E38E4u);                  // the handling scale (about 1/3.6)
}
// The model block: floats of the side's domain.
void carModelFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  gameCarConstants(side);
  SET_GPR_U32(&side.ctx, 4, kBuiltCar);
  SET_GPR_U32(&side.ctx, 5, rng.below(16));
  SET_GPR_U32(&side.ctx, 6, kModelBlock);
  for (std::uint32_t i = 0; i < 0x70u / 4; ++i) side.mem.write32(kModelBlock + 4 * i, gen_float_bits(rng, side.domain));
}
// A specification (any floats; the handling record's flag word nonzero, as it is in every snapshot: the original scales the record when it is zero) for
// the physics, with the car's mounts and the hub's streams.
void carPhysicsFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  gameCarConstants(side);
  SET_GPR_U32(&side.ctx, 4, kBuiltCar);
  SET_GPR_U32(&side.ctx, 5, kSpecTable + kSpecData);
  SET_GPR_U32(&side.ctx, 6, rng.below(2));
  for (std::uint32_t i = 0; i < 0x110u / 4; ++i) side.mem.write32(kSpecTable + kSpecData + 4 * i, gen_float_bits(rng, side.domain));
  side.mem.write32(kSpecTable + kSpecData + 0xECu, rng.below(3) == 0 ? 0u : 1u + rng.below(3));  // the flag: the handling record is scaled when it is zero
}
void playerSpecFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kBuiltCar);
  SET_GPR_U32(&side.ctx, 5, rng.u32());
}
// An AI car: the race mode (1 and 5 take the line-up), the hub's pointers to the specification table and the line-up table, and the records.
void aiSpecFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kBuiltCar);
  SET_GPR_U32(&side.ctx, 5, rng.below(4));
  static const std::uint32_t modes[] = {0, 1, 5, 3, 8};
  side.mem.write32(0x1DBFCE0u, modes[rng.below(5)]);
  side.mem.write32(spec_layout::kClassTablePointer, kSpecTable);
  side.mem.write32(spec_layout::kLineUpTablePointer, kLineUpTable);
  for (std::uint32_t i = 0; i < 4 * kSpecRecord / 4; ++i) side.mem.write32(kSpecTable + 4 * i, gen_float_bits(rng, side.domain));
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(kLineUpTable + 4 * i, rng.u32());
}

// What 0x219588 stores in the car that no record of the simulation holds (car_build.h): the offset vector's x, z and w (+0x490, +0x498, +0x49C), the unit at
// +0x4AC, and in each wheel (from +0x4C0, every 0x1E0 bytes) the x, z and w of the ride vector; and what 0x2199E0 stores at +0xC70 to +0xC7C (three constants).
constexpr std::uint32_t kWheelBlock = 0x4C0u, kWheelStride = 0x1E0u;
constexpr MaskedRange kBuildMasks[] = {
    {kBuiltCar + 0x490u, 4},  {kBuiltCar + 0x498u, 8},  {kBuiltCar + 0x4ACu, 4},
    {kBuiltCar + kWheelBlock + 0 * kWheelStride, 4}, {kBuiltCar + kWheelBlock + 0 * kWheelStride + 8, 8},
    {kBuiltCar + kWheelBlock + 1 * kWheelStride, 4}, {kBuiltCar + kWheelBlock + 1 * kWheelStride + 8, 8},
    {kBuiltCar + kWheelBlock + 2 * kWheelStride, 4}, {kBuiltCar + kWheelBlock + 2 * kWheelStride + 8, 8},
    {kBuiltCar + kWheelBlock + 3 * kWheelStride, 4}, {kBuiltCar + kWheelBlock + 3 * kWheelStride + 8, 8},
};
constexpr MaskedRange kPhysicsMasks[] = {{kBuiltCar + 0xC70u, 12}};

}  // namespace

bool carShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x219538: case 0x219588:
      *shape = {.fixup = &carModelFixup, .moderate_span = 8, .masked = kBuildMasks, .masked_count = std::size(kBuildMasks)}; return true;
    case 0x2199e0:
      *shape = {.fixup = &carPhysicsFixup, .moderate_span = 8, .masked = kPhysicsMasks, .masked_count = std::size(kPhysicsMasks)}; return true;
    case 0x219ba0:
      *shape = {.fixup = &playerSpecFixup}; return true;
    case 0x219ba8:
      *shape = {.fixup = &aiSpecFixup}; return true;
    case 0x208a58:
      *shape = {0, 0, 0, false, &recordInA1, 0}; return true;
    case 0x210e70:
      *shape = {0, 0, 0, false, &forceRatioFixup, 14}; return true;
    case 0x213338:
      *shape = {0, 1, 1u << 0, false, &bucketTableFixup, 0}; return true;
    case 0x211268:
      *shape = {0, 0, 0, false, &brakeForceFixup, 14}; return true;
    case 0x208ac8:
      *shape = {0, 0, 0, false, &recordInA0, 0}; return true;
    case 0x20c790:
      *shape = {0, 1, 1u << 0, false, &courseAngleFixup, 0}; return true;
    case 0x2084d0:
      *shape = {0, 0, 0, false, &wheelTravelFixup, 8}; return true;
    case 0x210f08:
      *shape = {.fixup = &steeringFixup, .moderate_span = 8}; return true;
    case 0x211178:
      *shape = {0, 0, 0, false, &rampedInputFixup, 0}; return true;
    case 0x2133e8:
      *shape = {.fixup = &engineFixup, .moderate_span = 3}; return true;
    case 0x212f38:
      *shape = {.fixup = &gearboxFixup, .moderate_span = 5}; return true;
    case 0x20c6d0:
      *shape = {.float_arguments = 1, .fixup = &coursePointFixup, .moderate_span = 8}; return true;
    case 0x2160a0:
      *shape = {.fixup = &padSourceFixup, .regions = {{{0x1DC0BC0, 0x50}}}}; return true;
    case 0x20a090:
      *shape = {.pointer_arguments = 1, .float_arguments = 1, .result_float_registers = 1u << 0, .moderate_span = 6, .entry_pc = 0x20A090};
      return true;
    case 0x211500:
      *shape = {.fixup = &overRevFixup, .moderate_span = 8, .entry_pc = 0x211500}; return true;
    case 0x204018:
      *shape = {.fixup = &rumbleFixup, .moderate_span = 4, .regions = {{{0x368380, 0x240}}}}; return true;
    case 0x20f770:
      *shape = {.fixup = &padOutputFixup, .regions = {{{0x368380, 0x240}}}}; return true;
    default: return false;
  }
}

// The functions of this group that hold more entries than the first: the case of the `index`th of them (from 0), run after the first. The
// first entry of 0x20FFA8 (the pad head) is answered by raceShape; its two others are here. A function is answered for `index` values it has
// and false after (the harness stops there and checks that nothing answers beyond kMaxExtraEntries).
bool carExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape) {
  if (address == 0x20a090 && index == 0) {
    *shape = {.fixup = &steeringTuningFixup, .moderate_span = 6, .entry_pc = 0x20A0B8};
    return true;
  }
  if (address == 0x204018 && index == 0) {
    *shape = {.fixup = &countdownFixup, .moderate_span = 4, .entry_pc = 0x204170, .regions = {{{0x1DC0B34, 0x40}}}};
    return true;
  }
  if (address == 0x20ffa8 && index == 0) {
    *shape = {.fixup = &steeringStageFixup, .moderate_span = 6, .entry_pc = 0x210860};
    return true;
  }
  if (address == 0x20ffa8 && index == 1) {
    *shape = {.fixup = &rateDriveFixup, .moderate_span = 4, .span_in_every_domain = true, .entry_pc = 0x210958, .regions = {{kScratchpad}}};
    return true;
  }
  if (address == 0x211500 && index == 0) {
    *shape = {.fixup = &padVibrationFixup, .moderate_span = 8, .entry_pc = 0x2115E0, .regions = {{{0x368380, 0x240}}}};
    return true;
  }
  return false;
}

}  // namespace kamata::v1::v0case
