// V0 cases of the ports of the computer drivers: random numbers, the pulse, lanes, catch-up, chase, avoidance, look-ahead: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

// The pulse: the car in a mode 0 or 1 (or another), the counter 4 or not, a pulse running or not, targets and values.
void pulseFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xE20u, rng.below(5) == 0 ? 2u : rng.below(2));
  side.mem.write32(kRecord + 0xC44u, rng.below(3) == 0 ? rng.below(6) : 4u);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  static const float amounts[] = {-2.0f, -0.5f, 0.0f, 0.5f, 1.0f, 3.0f};
  for (std::uint32_t offset : {0xE28u, 0xE2Cu, 0xE30u, 0xE34u, 0xE44u}) side.mem.write32(kRecord + offset, f32_bits(amounts[rng.below(6)]));
  side.mem.write32(kRecord + 0xE38u, f32_bits(rng.below(4) == 0 ? 0.0f : 0.01f * static_cast<float>(1 + rng.below(100))));
  side.mem.write32(kRecord + 0xE3Cu, f32_bits(rng.coin() ? -0.01f : 0.5f));
  side.mem.write32(kRecord + 0xE40u, f32_bits(0.25f * static_cast<float>(1 + rng.below(8))));
}
// The game's random state (a word of the window) and a car's (at the window's start): gp is placed so that both are inside.
void randomFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  (void)rng;
}
void randomFractionFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kWindow + 16 * rng.below(8));
  setGlobal(side, -0x7A5C, f32_bits(rng.coin() ? 65536.0f : 32768.0f));
}
void ringOffsetFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, rng.below(2000));
  SET_GPR_U32(&side.ctx, 5, rng.below(2000));
  setGlobal(side, -0x592C, 1 + rng.below(200));
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 1u : 0u);
}
// The next flagged node: the ring's size, the table of flag words (sparse bits) and two nodes.
void flaggedNodeFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 2 + rng.below(30);
  setGlobal(side, -0x592C, count);
  setGlobal(side, -0x5614, kWindow + 0x400u);
  for (std::uint32_t node = 0; node < count; ++node) side.mem.write32(kWindow + 0x400u + 4 * node, rng.u32() & rng.u32() & rng.u32() & rng.u32());
  SET_GPR_U32(&side.ctx, 4, rng.below(count));
  SET_GPR_U32(&side.ctx, 5, rng.below(count));
}
// The node bits: the same flag table, and the game's state word.
void nodeBitsFixup(Side& side, Rng& rng) {
  flaggedNodeFixup(side, rng);
  SET_GPR_U32(&side.ctx, 6, rng.below(side.mem.read32(GPR_U32(&side.ctx, 28) - 0x592Cu)));  // the second node; a1 is the node
  static const std::uint64_t modes[] = {0u, 0u, 1u, 1u, 2u, 1ull << 32, ~0ull};
  SET_GPR_U64(&side.ctx, 4, modes[rng.below(7)]);
  side.mem.write32(0x1DBFCFCu, rng.coin() ? 2u : rng.below(4));
}
// The detour: a car in the window with its nodes, flags, bits and phase, and the table and thresholds.
void detourFixup(Side& side, Rng& rng) {
  flaggedNodeFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kCar);
  const std::uint32_t count = rng.coin() ? side.mem.read32(GPR_U32(&side.ctx, 28) - 0x592Cu) : 203 + rng.below(198);  // sometimes long enough for the end of a detour (101 nodes)
  setGlobal(side, -0x592C, count);
  for (std::uint32_t node = 0; node < count; ++node) side.mem.write32(kWindow + 0x400u + 4 * node, rng.u32() & rng.u32() & rng.u32() & rng.u32());
  side.mem.write32(0x1DBFCFCu, rng.coin() ? 2u : rng.below(4));
  side.mem.write32(kCar + 0x1C4u, rng.below(5) == 0 ? 0u : 1u);
  side.mem.write32(kCar + 0x1BCu, rng.below(count));
  side.mem.write32(kCar + 0x1C0u, rng.below(count));
  side.mem.write32(kCar + 0xC4Cu, rng.below(8));
  side.mem.write32(kCar + 0xC50u, rng.below(3));
  static const float keys[] = {0.0f, 0.0005f, 0.123f, 5.0f, 100.0f, -3.5f, 300.0f};
  side.mem.write32(kCar + 0x1CCu, f32_bits(keys[rng.below(7)]));
  side.mem.write32(kCar + 0x4B4u, rng.coin() ? 0x11u : rng.below(24));
  static const float speeds[] = {0.0f, 3.0f, 10.0f, 50.0f};
  side.mem.write32(kCar + 0xCA8u, f32_bits(speeds[rng.below(4)]));
  setGlobal(side, -0x7D18, f32_bits(10.0f));
  side.mem.write32(kCar + 0x1E4u, rng.coin() ? 0u : rng.u32() | 1u);
  side.mem.write32(kCar + 0xC54u, (rng.u32() & 0xFFFF0000u) | rng.below(3));  // the halfword at 0xC54 is the low half of its word
  side.mem.write32(kCar + 0xC58u, rng.below(count));
}
void extentGapFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kPointee);
  SET_GPR_U32(&side.ctx, 6, rng.coin() ? 0u : rng.u32() | 1u);
}
// The rev band: the car's class, game mode and timer, the flags set or clear, a threshold above or below the revs.
void revBandFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xCE8u, kPointee);
  side.mem.write32(kRecord + 0x4B4u, rng.below(5) == 0 ? 12u + rng.below(3) : rng.below(12));
  side.mem.write32(0x1DC0140u, rng.below(4));
  side.mem.write32(0x1DC0138u, rng.below(600));
  side.mem.write32(kRecord + 0xE1Cu, rng.coin() ? 0x700u : (rng.coin() ? 0u : rng.u32() & 0x7FFu));
  side.mem.write32(kRecord + 0xED4u, f32_bits(500.0f + 500.0f * static_cast<float>(rng.below(14))));
  side.mem.write32(kRecord + 0xD10u, f32_bits(500.0f + 500.0f * static_cast<float>(rng.below(14))));
  side.mem.write32(kPointee + 0x7Cu, f32_bits(8000.0f));
  side.mem.write32(kPointee + 0xACu, f32_bits(2000.0f));
  setGlobal(side, -0x7A5C, f32_bits(65536.0f));
}
// The swerve: a course of nodes (0x28 bytes, angle at +0x18, length at +0x1C), the car on one, the speed, the flags that allow it.
void swerveFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 1 + rng.below(8);
  setGlobal(side, -0x592C, count);
  setGlobal(side, -0x5920, kPointee + 0x400u);
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(kPointee + 0x400u + 0x28u * i + 0x1Cu, f32_bits(1.0f + static_cast<float>(rng.below(40))));
  side.mem.write32(kRecord + 0xD6Cu, kPointee + 0x200u);
  side.mem.write32(kPointee + 0x208u, rng.below(5) == 0 ? f32_bits(-1.0f) : f32_bits(2.0f));
  side.mem.write32(kRecord + 0xC44u, rng.below(5) == 0 ? rng.below(5) : 4u);
  side.mem.write32(kRecord + 0xEA0u, rng.below(5) == 0 ? 1u : 0u);
  side.mem.write32(kRecord + 0x1BCu, rng.below(count));
  side.mem.write32(kRecord + 0xCA8u, f32_bits(rng.below(8) == 0 ? 0.0f : static_cast<float>(1 + rng.below(100))));
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 1u : 0u);
  setGlobal(side, -0x7C84, f32_bits(2.0f));
  setGlobal(side, -0x7C80, f32_bits(0.5f));
  setGlobal(side, -0x7A5C, f32_bits(65536.0f));
  const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), pi_words[i]);
}
// The driver input: the car's word, value and limit, the mode, the counter, plus everything the swerve planner it may run needs.
void driverInputFixup(Side& side, Rng& rng) {
  swerveFixup(side, rng);
  static const float speeds[] = {0.0f, 3.0f, 5.0f, 6.0f, 20.0f, 60.0f};
  side.mem.write32(kRecord + 0xCA8u, f32_bits(speeds[rng.below(6)]));
  side.mem.write32(kRecord + 0xE1Cu, rng.u32());
  side.mem.write32(kRecord + 0xCB8u, f32_bits(1.0f + static_cast<float>(rng.below(8))));
  side.mem.write32(kRecord + 0xE94u, f32_bits(0.5f * static_cast<float>(rng.below(30))));
  side.mem.write32(kRecord + 0xEC0u, rng.below(4));
  side.mem.write32(kRecord + 0xED0u, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(500)) - 250));
  side.mem.write32(kRecord + 0xE0Cu, rng.coin() ? 1u : 0u);
  setGlobal(side, -0x7C78, f32_bits(10.0f));
  setGlobal(side, -0x7C74, f32_bits(30.0f));
  setGlobal(side, -0x7C70, f32_bits(5.0f));
  setGlobal(side, -0x7C6C, f32_bits(0.3f));
}
// The lanes: the lane table (0x20 bytes each) and the course nodes (0x28 bytes each, room at +0x10 and +0x14), the car on both.
void laneFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(0x1DC0058u, kPointee + 0x100u);
  setGlobal(side, -0x5920, kPointee + 0x400u);
  static const float rooms[] = {0.5f, 3.0f, 5.0f, 8.0f, 12.0f};  // never 2: a room of nothing divides by zero
  for (std::uint32_t i = 0; i < 4; ++i) {
    side.mem.write32(kPointee + 0x100u + 0x20u * i + 0x14u, f32_bits(0.5f * static_cast<float>(rng.below(9)) - 2.0f));
    side.mem.write32(kPointee + 0x100u + 0x20u * i + 0x18u, f32_bits(rooms[rng.below(5)]));
    side.mem.write32(kPointee + 0x100u + 0x20u * i + 0x1Cu, f32_bits(rooms[rng.below(5)]));
    side.mem.write32(kPointee + 0x400u + 0x28u * i + 0x10u, f32_bits(rooms[rng.below(5)]));
    side.mem.write32(kPointee + 0x400u + 0x28u * i + 0x14u, f32_bits(rooms[rng.below(5)]));
  }
}
void lanePositionFixup(Side& side, Rng& rng) {
  laneFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  static const float xs[] = {-6.0f, -3.0f, -1.0f, -0.25f, 0.0f, 0.5f, 2.0f, 4.0f, 7.0f};
  side.ctx.f[12] = f32_from_bits(f32_bits(xs[rng.below(9)]));
}
void pulseSetupFixup(Side& side, Rng& rng) {
  laneFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, rng.below(7) < 3 ? 0u : (rng.below(7) < 5 ? 1u : 2u));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  side.mem.write32(kRecord + 0xE20u, rng.below(3));
  side.mem.write32(kRecord + 0x1BCu, rng.below(4));
  static const float xs[] = {-6.0f, -3.0f, -1.0f, 0.0f, 0.5f, 2.0f, 7.0f};
  side.mem.write32(kRecord + 0x1CCu, f32_bits(xs[rng.below(7)]));
  side.mem.write32(kRecord + 0xE30u, f32_bits(xs[rng.below(7)]));
}
// The catch-up state: the race mode, the car and the leader's car (score at +0x1F4), the limits, the class, lap and place.
void catchUpFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  const std::uint32_t leader = kPointee + 0x400u;
  side.mem.write32(0x1DBFCE0u, rng.below(5) == 0 ? rng.below(7) : (rng.coin() ? 1u : 5u));
  side.mem.write32(0x1DBFD18u, leader);
  side.mem.write32(0x1DBFD0Cu, rng.below(4));
  side.mem.write32(kRecord + 0x1F4u, 1000 + 100 * rng.below(30));
  side.mem.write32(leader + 0x1F4u, 1000 + 100 * rng.below(30));
  side.mem.write32(kRecord + 0xEC0u, rng.below(3));
  side.mem.write32(kRecord + 0xEC8u, rng.below(8));
  side.mem.write32(kRecord + 0xECCu, rng.below(8));
  side.mem.write32(kRecord + 0x4B4u, rng.below(3) == 0 ? 13u : 8 + rng.below(10));
  side.mem.write32(kRecord + 0x204u, rng.below(4));
  side.mem.write32(kRecord + 0x208u, rng.below(4));
  side.mem.write32(kRecord + 0x4B0u, rng.below(4));
}
// The chase: the race mode, the car and the leader's, all the flags and bands that choose the branches.
void chaseFixup(Side& side, Rng& rng) {
  laneFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kRecord);
  const std::uint32_t leader = kPointee + 0x600u;
  static const std::uint32_t modes[] = {0, 1, 2, 3, 4, 5, 6, 8};  // the words a writer produces (core/race_mode.h): the port refuses 7, 9 and the rest
  side.mem.write32(0x1DBFCE0u, modes[rng.below(8)]);
  side.mem.write32(0x1DBFD18u, leader);
  side.mem.write32(0x1DBFD0Cu, rng.below(3));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7CD8, f32_bits(0.5f));
  setGlobal(side, -0x7CD4, f32_bits(5.0f));
  static const float bands[] = {-12.0f, -5.0f, 0.5f, 1.0f, 2.0f, 3.0f, 5.0f};
  static const float lateral[] = {-1.0f, 0.0f, 0.5f, 1.5f, 3.0f};
  side.mem.write32(kRecord + 0xE48u, rng.below(5) == 0 ? 1u : 0u);
  side.mem.write32(kRecord + 0xE4Cu, rng.below(5) == 0 ? 1u : 0u);
  side.mem.write32(kRecord + 0xE84u, f32_bits(rng.below(4) == 0 ? 0.0f : 2.0f));
  side.mem.write32(kRecord + 0xE58u, f32_bits(bands[rng.below(7)]));
  static const std::uint32_t classes[] = {0xD, 0xF, 0x11, 0xC};
  side.mem.write32(kRecord + 0x4B4u, classes[rng.below(4)]);
  side.mem.write32(kRecord + 0x1B4u, rng.below(3) == 0 ? 1u : 0u);
  side.mem.write32(kRecord + 0xDD0u, rng.below(5) == 0 ? 0u : leader);
  static const std::int32_t gaps[] = {-6000, -4500, -2000, -1500, -1000, 0};
  side.mem.write32(kRecord + 0xDECu, static_cast<std::uint32_t>(gaps[rng.below(6)]));
  side.mem.write32(kRecord + 0x1CCu, f32_bits(lateral[rng.below(5)]));
  side.mem.write32(leader + 0x1CCu, f32_bits(lateral[rng.below(5)]));
  side.mem.write32(kRecord + 0xED0u, rng.below(3) == 0 ? 7u : 0u);
  side.mem.write32(kRecord + 0xCA8u, f32_bits(rng.coin() ? 3.0f : 8.0f));
  side.mem.write32(kRecord + 0x204u, rng.below(4));
  side.mem.write32(kRecord + 0x208u, rng.below(4));
  side.mem.write32(kRecord + 0x1BCu, rng.below(4));
  side.mem.write32(kRecord + 0xE20u, rng.below(3));
  side.mem.write32(kRecord + 0xE30u, f32_bits(lateral[rng.below(5)]));
  side.mem.write32(kRecord + 0x1D8u, f32_bits(lateral[rng.below(5)]));
  side.mem.write32(leader + 0x1D8u, f32_bits(lateral[rng.below(5)]));
}
// The avoidance: two lists of up to seven neighbouring cars with distances, extents and lateral positions, on top of the lanes.
void avoidFixup(Side& side, Rng& rng) {
  laneFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kRecord);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7CE0, f32_bits(0.5f));
  setGlobal(side, -0x7CDC, f32_bits(1.0f));
  static const float lateral[] = {-5.0f, -3.0f, -1.0f, 0.0f, 0.5f, 2.0f, 4.0f};
  side.mem.write32(kRecord + 0x1BCu, rng.below(4));
  side.mem.write32(kRecord + 0x1CCu, f32_bits(lateral[rng.below(7)]));
  side.mem.write32(kRecord + 0x58u, f32_bits(static_cast<float>(rng.below(20))));
  side.mem.write32(kRecord + 0x78u, f32_bits(static_cast<float>(rng.below(20))));
  side.mem.write32(kRecord + 0xE20u, rng.below(2));
  side.mem.write32(kRecord + 0x1D8u, f32_bits(lateral[rng.below(7)]));
  for (const std::uint32_t list : {0xD98u, 0xDD0u}) {
    const std::uint32_t count = rng.below(8);
    for (std::uint32_t i = 0; i < 7; ++i) {
      const std::uint32_t other = kPointee + 0x600u + 0x100u * (i + (list == 0xDD0u ? 7u : 0u) % 8u);
      side.mem.write32(kRecord + list + 4 * i, i < count ? other : 0u);
      side.mem.write32(kRecord + list + 0x1Cu + 4 * i, 5 + rng.below(40));
      side.mem.write32(other + 0x58u, f32_bits(static_cast<float>(rng.below(60))));
      side.mem.write32(other + 0x78u, f32_bits(static_cast<float>(rng.below(60))));
      side.mem.write32(other + 0x1CCu, f32_bits(lateral[rng.below(7)]));
    }
  }
}
// The gap pick: one to two cars in the way with lateral positions, the bounds, the lanes; an output pair in the window.
void gapPickFixup(Side& side, Rng& rng) {
  laneFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 5, kWindow + 16 * rng.below(8));
  static const float lateral[] = {-5.0f, -3.0f, -1.0f, 0.0f, 0.5f, 2.0f, 4.0f};
  side.mem.write32(kRecord + 0x1BCu, rng.below(4));
  side.mem.write32(kRecord + 0xE64u, rng.below(6) == 0 ? 0u : 1 + rng.below(2));
  for (const std::uint32_t offset : {0xE5Cu, 0xE60u}) side.mem.write32(kRecord + offset, f32_bits(lateral[rng.below(7)]));
  side.mem.write32(kRecord + 0xE68u, f32_bits(-3.0f - static_cast<float>(rng.below(4))));
  side.mem.write32(kRecord + 0xE6Cu, f32_bits(3.0f + static_cast<float>(rng.below(4))));
}
// The approach of the listed cars (0x204F90): the car, up to seven listed cars (a null pointer ends the list) with their words, positions,
// flags and values, the game's constants, and the soonest kept so far (at most two).
void approachFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t listed = rng.below(9) == 0 ? 0u : 1 + rng.below(7);
  for (std::uint32_t i = 0; i < 7; ++i) {
    side.mem.write32(kCar + 0xD98u + 4 * i, i < listed ? kWindow + 0x100u + 0x1E0u * i : 0u);
    side.mem.write32(kCar + 0xDB4u + 4 * i, rng.below(6));
    if (i < listed) side.mem.write32(kWindow + 0x100u + 0x1E0u * i + 0x1B0u, rng.below(3) == 0 ? 1u : 0u);
  }
  side.mem.write32(kCar + 0xE64u, rng.below(3));
  setGlobal(side, -0x7CF0, f32_bits(0.5f));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7CEC, f32_bits(2.0f));
  side.mem.write32(0x333B08u, f32_bits(5.0f));
  side.mem.write32(0x333B0Cu, f32_bits(10.0f));
}
// The glue function 0x205FE8 (the lane planning) calls the planners of the driver, which here run on a car of zeros (so that they walk nothing and
// divide by nothing that is zero): the glue's own decisions are what these cases check, the planners' arithmetic is checked by their own.
void glueFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  for (std::uint32_t offset = 0; offset < 0x1000u; offset += 4) side.mem.write32(kCar + offset, 0u);
  setGlobal(side, -0x592C, 8);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x7A5C, f32_bits(65536.0f));
  setGlobal(side, -0x7CC0, f32_bits(2.0f));
  side.mem.write32(0x333B08u, f32_bits(5.0f));
  side.mem.write32(0x333B0Cu, f32_bits(10.0f));
  side.mem.write32(0x333B10u, f32_bits(10.0f));
  side.mem.write32(0x1DC0140u, rng.below(4));
  side.mem.write32(kCar + 0xE20u, rng.below(2));
  side.mem.write32(kCar + 0xE18u, rng.u32());
  side.mem.write32(kCar + 0xE3Cu, f32_bits(rng.below(3) == 0 ? 1.0f : 0.0f));
  side.mem.write32(kCar + 0xE38u, f32_bits(rng.below(3) == 0 ? 1.0f : 0.0f));
  side.mem.write32(kCar + 0xE2Cu, f32_bits(0.25f * static_cast<float>(rng.below(5))));
}
// The drivetrain step (0x206EC0): the car, its engine data (the gear tables at +0x90, the redline and idle at +0x7C and +0x80, the gear count at +0x78, the
// brake gain at +0xB0, the rest the window's noise kept clear of zero), the engine's, the gearbox's and the pedals' words of the game, the launch assist's
// tuning record and its words. The five stages the step runs are the ported ones on the port's side and the generated ones on the other. (The fixtures of the
// stages' own cases are in v0_case_car.cpp and v0_case_pad.cpp; this one merges what the step reads.)
constexpr std::uint32_t kEngineData = kWindow + 0x3400u;
void drivetrainFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  for (std::uint32_t offset = 0; offset < 0xB4u; offset += 4) side.mem.write32(kEngineData + offset, moderateBits(rng, 3));
  side.mem.write32(kCar + 0xCE8u, kEngineData);
  side.mem.write32(kCar + 0xCECu, rng.below(4) == 0 ? 1u : 0u);                              // manual
  side.mem.write32(kCar + 0xCF0u, rng.below(3) == 0 ? rng.below(4) : 0u);                    // the shift state
  side.mem.write32(kCar + 0xCF4u, rng.below(15));                                            // its timer
  side.mem.write32(kCar + 0xCF8u, rng.below(8));                                             // the gear
  static const float engagements[] = {-1.0f, 0.0f, 0.5f, 1.0f};
  side.mem.write32(kCar + 0xCFCu, f32_bits(engagements[rng.below(4)]));
  side.mem.write32(kCar + 0xC44u, rng.below(3) == 0 ? 4u : rng.below(8));
  side.mem.write32(kEngineData + 0x78u, 1 + rng.below(8));                                   // the gear count
  for (std::uint32_t g = 0; g < 8; ++g) side.mem.write32(kEngineData + 0x90u + 4 * g, f32_bits(1000.0f + 500.0f * static_cast<float>(rng.below(14))));
  side.mem.write32(kEngineData + 0xACu, f32_bits(500.0f + 500.0f * static_cast<float>(rng.below(8))));
  side.mem.write32(kEngineData + 0x7Cu, f32_bits(4000.0f + 100.0f * static_cast<float>(rng.below(60))));
  side.mem.write32(kEngineData + 0x80u, f32_bits(500.0f + 50.0f * static_cast<float>(rng.below(10))));
  side.mem.write32(kCar + 0xD10u, f32_bits(100.0f * static_cast<float>(rng.below(70))));     // the revs
  side.mem.write32(kCar + 0x3DCu, rng.coin() ? 1u : 0u);
  side.mem.write32(0x1DC0140u, rng.below(4));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  for (std::int32_t offset = -0x7A0C; offset <= -0x79D4; offset += 4) setGlobal(side, offset, moderateBits(rng, 3));
  static const float thresholds[] = {-1.0f, 0.0f, 0.5f, 2.0f};
  for (std::int32_t offset : {-0x7A20, -0x7A1C, -0x7A18}) setGlobal(side, offset, f32_bits(thresholds[rng.below(4)]));
  for (std::int32_t offset : {-0x7A14, -0x7A10}) setGlobal(side, offset, f32_bits(0.5f + 0.5f * static_cast<float>(rng.below(4))));
  setGlobal(side, -0x7AA8, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));        // the throttle's divisors, which are not zero
  setGlobal(side, -0x7AA4, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));
  setGlobal(side, -0x7AA0, f32_bits(1.0f + 8.0f * static_cast<float>(rng.below(8))));        // the brake's divisor, threshold and scale
  setGlobal(side, -0x7A9C, f32_bits(0.25f * static_cast<float>(rng.below(4))));
  setGlobal(side, -0x7A98, f32_bits(0.5f * static_cast<float>(1 + rng.below(6))));
  side.mem.write32(kCar + 0xE1Cu, rng.u32());                                                // the pad word
  const float shares[] = {2.0f, 0.5f, 100.0f, 4.0f};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, -0x7C68 + 4 * static_cast<std::int32_t>(i), f32_bits(shares[i]));
  setGlobal(side, -0x7C58, f32_bits(3.0f));
  side.mem.write32(kCar + 0x348u, f32_bits(0.5f * static_cast<float>(rng.below(8))));
  side.mem.write32(kCar + 0xD34u, f32_bits(0.5f * static_cast<float>(rng.below(4))));
  static const float remaining[] = {-1.0f, 0.0f, 0.01f, 0.5f, 3.0f};
  side.mem.write32(kCar + 0xEB8u, f32_bits(remaining[rng.below(5)]));
  side.mem.write32(kCar + 0xEBCu, kWindow + 0x3000u);
  side.mem.write32(kWindow + 0x310Cu, f32_bits(rng.coin() ? 30.0f : 120.0f));
  side.mem.write32(kWindow + 0x3110u, f32_bits(0.5f * static_cast<float>(1 + rng.below(6))));
  side.mem.write32(kCar + 0xD64u, rng.coin() ? 0u : f32_bits(1.0f));
  side.mem.write32(kCar + 0xD0Cu, rng.coin() ? 0u : f32_bits(1.0f));
}
// The look-ahead: both tables of the course with lengths that end the walk, the angle constants, a car in either mode.
void lookAheadFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 41 + rng.below(24);  // the look-ahead reaches up to 40 nodes back: a shorter course would index below the table
  setGlobal(side, -0x592C, count);
  setGlobal(side, -0x5920, kPointee + 0xA00u);
  side.mem.write32(0x1DC0058u, kPointee + 0x100u);
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  static const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), pi_words[i]);
  const std::int32_t high[] = {-0x7CBC, -0x7CAC, -0x7C98, -0x7C90};   // pi
  const std::int32_t turn[] = {-0x7CB8, -0x7CA8, -0x7C9C, -0x7C8C, -0x7CB0, -0x7CA0};  // 2 pi
  const std::int32_t low[] = {-0x7CB4, -0x7CA4, -0x7C94, -0x7C88};  // -pi
  for (const std::int32_t offset : high) setGlobal(side, offset, 0x40490FDBu);
  for (const std::int32_t offset : turn) setGlobal(side, offset, 0x40C90FDBu);
  for (const std::int32_t offset : low) setGlobal(side, offset, 0xC0490FDBu);
  static const float angles[] = {-3.0f, -1.5f, -0.5f, 0.0f, 0.5f, 1.5f, 3.0f};
  for (std::uint32_t i = 0; i < 64; ++i) {
    const std::uint32_t lane = kPointee + 0x100u + 0x20u * i;
    side.mem.write32(lane + 8u, f32_bits(angles[rng.below(7)]));
    side.mem.write32(lane + 0xCu, f32_bits(2.0f + static_cast<float>(rng.below(5))));
    side.mem.write32(lane + 0x10u, f32_bits(0.1f * static_cast<float>(rng.below(4))));
    side.mem.write32(lane + 0x18u, f32_bits(1.0f + static_cast<float>(rng.below(8))));
    side.mem.write32(lane + 0x1Cu, f32_bits(1.0f + static_cast<float>(rng.below(8))));
    const std::uint32_t node = kPointee + 0xA00u + 0x28u * i;
    side.mem.write32(node + 0x18u, f32_bits(angles[rng.below(7)]));
    side.mem.write32(node + 0x1Cu, f32_bits(1.0f + static_cast<float>(rng.below(5))));
    side.mem.write32(node + 0x20u, f32_bits(0.1f * static_cast<float>(rng.below(5))));
  }
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 1u : 0u);
  side.mem.write32(kRecord + 0xE20u, rng.coin() ? 0u : 1u);
  side.mem.write32(kRecord + 0x1BCu, rng.below(count));
  side.mem.write32(kRecord + 0xCA8u, f32_bits(static_cast<float>(rng.below(150))));
  side.mem.write32(kRecord + 0xE90u, f32_bits(angles[rng.below(7)]));
  side.mem.write32(kRecord + 0x4A0u, f32_bits(angles[rng.below(7)]));
  // the spread and the lateral position are small enough that a step always covers some distance (the original would not end)
  side.mem.write32(kRecord + 0xE2Cu, f32_bits(0.1f * static_cast<float>(rng.below(5)) - 0.2f));
  side.mem.write32(kRecord + 0x1CCu, f32_bits(0.5f * static_cast<float>(rng.below(5)) - 1.0f));
}
void randomFractionNearFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x7A64, f32_bits(rng.coin() ? 65536.0f : 32768.0f));
}

}  // namespace

bool driverShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x206158:
      *shape = {.fixup = &pulseFixup, .moderate_span = 4}; return true;
    case 0x211aa0:
      *shape = {.fixup = &randomFixup, .result_gprs = 1u << 2}; return true;
    case 0x211ae0:
      *shape = {.fixup = &randomFixup, .result_gprs = 1u << 2}; return true;
    case 0x211b20:
      *shape = {.result_float_registers = 1u << 0, .fixup = &randomFractionNearFixup}; return true;
    case 0x2138b0:
      *shape = {.fixup = &ringOffsetFixup, .result_gprs = 1u << 2}; return true;
    case 0x211bd0:
      *shape = {.pointer_arguments = 1, .result_gprs = 1u << 2}; return true;
    case 0x211c10:
      *shape = {.result_float_registers = 1u << 0, .fixup = &randomFractionFixup}; return true;
    case 0x299268: case 0x2992f8:
      *shape = {.fixup = &flaggedNodeFixup, .result_gprs = 1u << 2}; return true;
    case 0x20df30:
      *shape = {.fixup = &nodeBitsFixup, .result_gprs = 1u << 2}; return true;
    case 0x204338:
      *shape = {.fixup = &detourFixup, .moderate_span = 6}; return true;
    case 0x2046f8:
      *shape = {.fixup = &ringOffsetFixup, .result_gprs = 1u << 2}; return true;
    case 0x204c28:
      *shape = {.result_float_registers = 1u << 0, .fixup = &extentGapFixup, .moderate_span = 6}; return true;
    case 0x203a70:
      *shape = {}; return true;
    case 0x206b78:
      *shape = {.fixup = &revBandFixup, .moderate_span = 6}; return true;
    case 0x206898:
      *shape = {.fixup = &swerveFixup, .moderate_span = 4}; return true;
    case 0x206c98:
      *shape = {.fixup = &driverInputFixup, .moderate_span = 4}; return true;
    case 0x204c68:
      *shape = {.result_float_registers = 1u << 0, .fixup = &lanePositionFixup, .moderate_span = 4}; return true;
    case 0x204d20:
      *shape = {.result_float_registers = 1u << 0, .fixup = &lanePositionFixup, .moderate_span = 4}; return true;
    case 0x204db8:
      *shape = {.fixup = &pulseSetupFixup, .moderate_span = 4, .entry_pc = 0x204DB8}; return true;
    case 0x205e90:
      *shape = {.fixup = &catchUpFixup, .regions = {{{0x1DE0EF0, 0xC0}}}}; return true;
    case 0x205af0:
      *shape = {.fixup = &chaseFixup, .moderate_span = 4}; return true;
    case 0x205798:
      *shape = {.fixup = &avoidFixup, .moderate_span = 4}; return true;
    case 0x205348:
      *shape = {.fixup = &gapPickFixup, .moderate_span = 4, .result_gprs = 1u << 2}; return true;
    case 0x204f90:
      *shape = {.fixup = &approachFixup, .moderate_span = 4, .result_gprs = 1u << 2}; return true;
    case 0x205fe8:
      *shape = {.fixup = &glueFixup, .moderate_span = 4}; return true;
    case 0x206ec0:
      *shape = {.fixup = &drivetrainFixup, .moderate_span = 4}; return true;
    case 0x206388:
      *shape = {.fixup = &lookAheadFixup, .moderate_span = 4}; return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case
