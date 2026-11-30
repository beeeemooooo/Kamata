// V0 cases of the ports of the race bookkeeping: the list of cars, their order, ranking and neighbours, the pad channel, player flags, voices, the quad frame: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"
#include "uncompared_scratch.h"

namespace kamata::v1::v0case {

namespace {

// The car record of a snapshot: the race's list with cars in the window, the record to fill and the threshold.
void carSnapshotFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x1000u);
  const std::uint32_t index = rng.below(4);
  SET_GPR_U32(&side.ctx, 5, index);
  for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(0x1DBFD54u + 4 * i, kCar);  // one car in the window, listed four times
  setGlobal(side, -0x79C0, f32_bits(0.5f));
  const std::uint32_t car = kCar;
  static const float levels[] = {0.0f, 0.5f, 0.6f, 2.0f, -1.0f};
  static const float scalars[] = {0.0f, -0.0f, 1.5f, 65535.5f, 70000.0f, -3.0f, 2147483648.0f, 4294967040.0f, 4294967296.0f, 1.0e10f};
  side.mem.write32(car + 0xD04u, f32_bits(levels[rng.below(5)]));
  side.mem.write32(car + 0xD10u, f32_bits(scalars[rng.below(10)]));
}
// The excursion mark of a player: the player's car, the list, the record of 0x90 bytes a player and the constants.
void excursionMarkFixup(Side& side, Rng& rng) {
  carSnapshotFixup(side, rng);
  const std::uint32_t player = rng.below(4);
  SET_GPR_U32(&side.ctx, 4, player);
  SET_GPR_U32(&side.ctx, 5, 0);
  side.mem.write32(0x1DBFD8Cu, rng.below(3));
  for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(0x1DBFD20u + 4 * i, kCar);
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(0x1DBFD54u + 4 * i, kCar);
  static const std::uint32_t strengths[] = {0, 0, 5, 200, 255};
  side.mem.write32(kCar + 0xD5Cu, strengths[rng.below(5)]);
  static const float values[] = {0.0f, -0.0f, 0.25f, -2.0f, 8.0f, 0.001f};
  side.mem.write32(kCar + 0xEB4u, f32_bits(values[rng.below(6)]));
  side.mem.write32(kCar + 0x3DAu - 2u, (rng.coin() ? 0u : 1u + rng.below(65535)) << 16 | (rng.u32() & 0xFFFFu));  // the halfword at 0x3DA is the high half of the word at 0x3D8
  setGlobal(side, -0x79AC, f32_bits(rng.coin() ? 1.0f : 4.0f));
  setGlobal(side, -0x79A8, f32_bits(rng.coin() ? 0.1f : 0.5f));
  setGlobal(side, -0x79A4, f32_bits(255.0f));
}
void ringPairFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 2 + rng.below(40);
  setGlobal(side, -0x592C, count);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x100u);
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x110u);
  side.mem.write32(kWindow + 0x100u, rng.below(count + 2));
  side.mem.write32(kWindow + 0x110u, rng.below(count + 2));
}
void carListFixup(Side& side, Rng& rng) {
  const std::uint32_t count = rng.below(7);
  side.mem.write32(0x1DBFD14u, count);
  for (std::uint32_t i = 0; i < 7; ++i) side.mem.write32(0x1DBFD54u + 4 * i, kWindow + 0x100u + 0x40u * i);
}
void tablePointerFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  for (std::uint32_t i = 0; i < 8; ++i) side.mem.write32(GPR_U32(&side.ctx, 28) - 0x5650u + 4 * i, kWindow + 0x100u + 0x100u * i);
  SET_GPR_U32(&side.ctx, 4, rng.below(8));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
}
// The pad channel: a player's record in the table at 0x368380 (the extra region), and requests that are 64-bit registers.
void padChannelFixup(Side& side, Rng& rng) {
  static const std::uint64_t requests[] = {0u, 1u, 2u, 3u, 4u, ~0ull, 1ull << 40, 0x100000000ull + 1u, 0x80000000ull};
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  SET_GPR_U64(&side.ctx, 5, requests[rng.below(9)]);
  SET_GPR_U32(&side.ctx, 6, rng.below(3) == 0 ? rng.u32() : rng.below(300));
}
void padRequestFixup(Side& side, Rng& rng) {
  padChannelFixup(side, rng);
  static const std::uint64_t kinds[] = {0u, 0u, 1u, 1u, 1u, 2u, 1ull << 32, ~0ull};
  SET_GPR_U64(&side.ctx, 5, kinds[rng.below(8)]);
  static const std::uint32_t states[] = {0, 1, 2, 3, 4, 0xFFFFFFFFu};
  side.mem.write32(0x1DC0140u, states[rng.below(6)]);
  side.mem.write32(0x1DC0BD8u, rng.below(3));
  SET_GPR_U32(&side.ctx, 6, rng.below(4) == 0 ? rng.below(2) : 1 + rng.below(300));
}
// The jump table of 0x20FC80 (35 code addresses at 0x31E570): the generated function reads it from memory and jumps through it.
void writePadInputJumpTable(Side& side) {
  static const std::uint32_t targets[35] = {0x20fcd0, 0x20fcdc, 0x20fce8, 0x20fcf4, 0x20fd00, 0x20fd0c, 0x20fd18, 0x20fd20, 0x20fd28,
                                            0x20fd30, 0x20fd38, 0x20fd40, 0x20fd48, 0x20fd50, 0x20fd58, 0x20fd60, 0x20fd68, 0x20fd70,
                                            0x20fd58, 0x20fd60, 0x20fd68, 0x20fd70, 0x20fd78, 0x20fd80, 0x20fd88, 0x20fd90, 0x20fd98,
                                            0x20fda0, 0x20fda8, 0x20fdb0, 0x20fdb8, 0x20fdc0, 0x20fdc8, 0x20fdd0, 0x20fdd8};
  for (std::uint32_t i = 0; i < 35; ++i) side.mem.write32(0x31E570u + 4 * i, targets[i]);
}
// The pad reading (0x20FC80): a player's record of the table at 0x368380 (the extra region, noise), an input number from before 1 to
// past 35 and a tick selector that is a 64-bit register (a value with only high bits set is nonzero).
void padInputFixup(Side& side, Rng& rng) {
  writePadInputJumpTable(side);
  static const std::uint64_t ticks[] = {0u, 0u, 1u, 2u, 1ull << 40, ~0ull};
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  SET_GPR_S32(&side.ctx, 5, static_cast<std::int32_t>(rng.below(42)) - 3);
  SET_GPR_U64(&side.ctx, 6, ticks[rng.below(6)]);
}
// The axis rescale (0x20FDE8): readings on both sides of zero and around the range, a range that may be empty or backwards.
void axisFixup(Side& side, Rng& rng) {
  static const std::int32_t edges[] = {-300, -128, -127, -1, 0, 1, 2, 5, 40, 64, 100, 126, 127, 128, 255, 300};
  const std::int32_t lower = rng.coin() ? static_cast<std::int32_t>(rng.below(200)) - 50 : static_cast<std::int32_t>(rng.below(4)) * 30;
  const std::int32_t upper = lower + static_cast<std::int32_t>(rng.below(260)) - 20;
  SET_GPR_S32(&side.ctx, 4, rng.coin() ? edges[rng.below(16)] : static_cast<std::int32_t>(rng.below(700)) - 350);
  SET_GPR_S32(&side.ctx, 5, lower);
  SET_GPR_S32(&side.ctx, 6, upper);
}
// The pad steering (0x20FE78): a player, the analog mode of each player's record (0, or a row of the table of ranges at 0x2E27E0 whose
// rows are ranges that may be empty or backwards).
void padSteeringFixup(Side& side, Rng& rng) {
  writePadInputJumpTable(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  for (std::uint32_t player = 0; player < 4; ++player)
    side.mem.write32(0x1DBFAF0u + 0x5Cu * player + 0x44u, rng.below(3) == 0 ? 0u : 1u + rng.below(8));
  for (std::uint32_t row = 0; row < 8; ++row) {
    const std::int32_t lower = static_cast<std::int32_t>(rng.below(120));
    side.mem.write32(0x2E27E0u + 8u * row, static_cast<std::uint32_t>(lower));
    side.mem.write32(0x2E27E4u + 8u * row, static_cast<std::uint32_t>(lower + static_cast<std::int32_t>(rng.below(140)) - 10));
  }
}
// The head of 0x20FFA8, the pad of a player: the pad records of both players (a connected pad of the kind the setup is meant for most of the
// time, one of the five schemes, mostly), the setup records with scheme bytes drawn from the inputs the schemes treat specially, the
// tables of ranges, the jump tables (the scheme table at 0x31E600 holds the five entries of the code), the flag that holds the pads and the
// throttle flags. The pad, setup and flag regions are the extras: filled with noise first, then written here.
void padControlsFixup(Side& side, Rng& rng) {
  writePadInputJumpTable(side);
  static const std::uint32_t schemes[5] = {0x210064, 0x2100c0, 0x210254, 0x2104f4, 0x2105ec};
  for (std::uint32_t i = 0; i < 5; ++i) side.mem.write32(0x31E600u + 4 * i, schemes[i]);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, rng.below(2));
  for (std::uint32_t player = 0; player < 2; ++player) {
    const std::uint32_t pad = 0x368380u + 0x90u * player;
    side.mem.write32(pad + 0x10u, rng.below(10) == 0 ? 0xFFFFFFFFu : rng.below(3));
    side.mem.write32(pad + 0xCu, rng.below(8) == 0 ? rng.below(0x100) : 0x6Eu);
    side.mem.write32(pad + 0x14u, rng.below(10) == 0 ? 5 + rng.below(4) : rng.below(5));
    const std::uint32_t setup = 0x1DBFAF0u + 0x5Cu * player;
    // The first byte of a scheme names the steering (6 the buttons, 15 and 17 sticks, 0x1B the pad's steering, 16 nothing the scheme
    // knows), the second and third the pedals (16 the stick, 20 and 22 or 21 and 22 the analog bytes of scheme 3, a button, a button plus
    // 0x15, or any number), the others buttons.
    static const std::uint8_t steers[] = {6, 15, 17, 0x1B, 16, 0, 0x12};
    static const std::uint8_t throttles[] = {16, 0x14, 0x16, 0x15, 1, 5, 14, 0x16, 0x17, 0x23, 0};
    static const std::uint8_t brakes[] = {16, 0x15, 0x16, 0x14, 2, 9, 0x17, 0x1D, 0x23, 0};
    for (std::uint32_t scheme = 0; scheme < 5; ++scheme) {
      const std::uint32_t at = setup + 8u * scheme;
      const auto byte = [&](std::uint32_t offset, std::uint32_t value) { writeByte(side, at + offset, value); };
      byte(0, steers[rng.below(7)]);
      byte(1, rng.below(4) == 0 ? rng.below(40) : throttles[rng.below(11)]);
      byte(2, rng.below(4) == 0 ? rng.below(40) : brakes[rng.below(10)]);
      for (std::uint32_t i = 3; i < 8; ++i) byte(i, rng.below(3) == 0 ? rng.below(40) : 1 + rng.below(14));
    }
    const auto setupByte = [&](std::uint32_t offset, std::uint32_t value) { writeByte(side, setup + offset, value); };
    setupByte(0x44, rng.below(3) == 0 ? 0 : 1 + rng.below(8));
    setupByte(0x45, rng.below(3) == 0 ? 0 : 1 + rng.below(8));
    setupByte(0x46, rng.below(3) == 0 ? 0 : 1 + rng.below(8));
    side.mem.write32(setup + 0x54u, rng.below(40));
    side.mem.write32(setup + 0x58u, rng.below(40));
  }
  for (std::uint32_t entry = 0; entry < 0x100; ++entry) {
    const std::int32_t lower = static_cast<std::int32_t>(rng.below(120));
    side.mem.write32(0x2E27C8u + 8u * entry, static_cast<std::uint32_t>(lower));
    side.mem.write32(0x2E27CCu + 8u * entry, static_cast<std::uint32_t>(lower + static_cast<std::int32_t>(rng.below(140)) - 10));
  }
  side.mem.write32(0x1DC0150u, rng.below(3) == 0 ? 1 + rng.below(3) : 0u);
  const std::uint32_t held0 = rng.below(3) == 0 ? 0u : rng.below(4);
  const std::uint32_t held1 = rng.below(3) == 0 ? 0u : rng.below(4);
  side.mem.write32(0x1DC0B7Cu, held0 | held1 << 16);  // the held flags of both players, a halfword each
}
// The cars of the race sorted: up to six cars in the window with keys in a small range (ties), the record the sorted list goes to.
constexpr std::uint32_t kOrderedCarsMax = 14;  // sim::kMaxRaceCars
void carOrderFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = rng.below(kOrderedCarsMax + 1);
  const std::uint32_t ring = 2 + rng.below(40);
  side.mem.write32(0x1DBFD14u, count);
  for (std::uint32_t i = 0; i < kOrderedCarsMax; ++i) {
    side.mem.write32(0x1DBFD54u + 4 * i, kWindow + 0x200u * i);
    side.mem.write32(kWindow + 0x200u * i + 0x1F0u, rng.below(rng.coin() ? ring : 4));
  }
  setGlobal(side, -0x5928, kWindow + 0x3000u);  // the work record (3.4 KB of fields) after the cars' words, which reach up to +0x2818
  setGlobal(side, -0x5934, ring);
}
// The race's list of cars (0x01DBFD14, 0x01DBFD54): `count` cars in the window, 0x20 bytes apart, with the key at +0x1F4 from a small
// range (ties) and the working record the sorts write into (the global at gp - 0x5928).
constexpr std::uint32_t kListCar = kWindow + 0x100u;
void raceListFixup(Side& side, Rng& rng, std::uint32_t count, std::uint32_t keyRange, std::uint32_t stride = 0x20u) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(0x1DBFD14u, count);
  for (std::uint32_t i = 0; i < 14; ++i) {
    side.mem.write32(0x1DBFD54u + 4 * i, kListCar + stride * i);
    side.mem.write32(kListCar + stride * i + 0x1F4u, rng.below(keyRange));
  }
  setGlobal(side, -0x5928, kWindow + 0x2000u);
  setGlobal(side, -0x5934, 2 + rng.below(40));
}
void rankFixup(Side& side, Rng& rng) {
  raceListFixup(side, rng, rng.below(15), rng.coin() ? 40 : 4, 0x28u);  // 0x28 apart: the words of a car's view (car_list_view.h) of two cars never share a byte
  static const std::uint32_t states[] = {0, 1, 3, 4, 7};
  side.mem.write32(0x1DC0140u, states[rng.below(5)]);
}
void neighboursFixup(Side& side, Rng& rng) {
  const std::uint32_t count = 1 + rng.below(14);
  raceListFixup(side, rng, count, rng.coin() ? 40 : 4);
  SET_GPR_U32(&side.ctx, 4, kListCar + 0x20u * rng.below(count));
}
// 0x80 apart: the lists of two cars (0x70 bytes from +0xD98) never share a byte, as the V1 thunk's views of them must not (simstate.md 7.5).
void allNeighboursFixup(Side& side, Rng& rng) { raceListFixup(side, rng, rng.below(15), rng.coin() ? 40 : 4, 0x80u); }
void markSlotFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  SET_GPR_U32(&side.ctx, 5, rng.below(2));
}
// The trails' fade (the second entry of 0x229138): the status bytes of the slots (a negative one ends the list), the tick counter.
void trailLevelsFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x5820, rng.below(18));
  const std::uint32_t voices = rng.below(4);
  for (std::uint32_t voice = 0; voice <= 3; ++voice)
    side.mem.write32(0x1DE0EF0u + voice * 0x2Cu, voice < voices ? rng.below(128) : 0x80u | rng.below(128));
}
// The status slots (0x2289F8): up to 16 slots of 0x2C bytes (a negative first byte ends the list), modes 0 to 3 and flags, levels around
// the limits, the counter, an amount around the ceiling, and the table of ceilings; then the trails' fade it ends in.
void statusSlotsFixup(Side& side, Rng& rng) {
  trailLevelsFixup(side, rng);
  const std::uint32_t slots = rng.below(17);
  static const float ceilings[] = {0.0f, 0.5f, 1.0f, 4.0f, 100.0f};
  for (std::uint32_t i = 0; i < 128; ++i) side.mem.write32(0x2F55F0u + 4 * i, f32_bits(ceilings[rng.below(5)]));
  static const std::int32_t levels[] = {-300, -1, 0, 0x1F, 0x20, 0x2F, 0x30, 0x31, 0x50, 0xFF, 0x100, 0x11F, 0x300};
  static const float amounts[] = {-1.0f, 0.0f, 0.2f, 1.0f, 3.9f, 4.0f, 50.0f, 200.0f};
  for (std::uint32_t slot = 0; slot < 16; ++slot) {
    const std::uint32_t at = 0x1DE0EF0u + slot * 0x2Cu;
    const std::uint32_t index = slot < slots ? rng.below(128) : 0x80u | rng.below(128);
    const std::uint32_t mode = rng.below(5) == 0 ? 0x80u | rng.below(4) : rng.below(4);
    side.mem.write32(at, index | (mode << 8) | (rng.below(2) << 16) | (rng.below(2) << 24));
    side.mem.write32(at + 4, rng.below(2));
    for (const std::uint32_t offset : {0x8u, 0xCu, 0x10u, 0x18u, 0x1Cu, 0x20u}) side.mem.write32(at + offset, static_cast<std::uint32_t>(levels[rng.below(13)]));
    side.mem.write32(at + 0x14u, rng.below(20));
    side.mem.write32(at + 0x24u, f32_bits(amounts[rng.below(8)]));
  }
}
void playerFlagsFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kCar);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t player = rng.below(4);
  side.mem.write32(kCar + 0x4B0u, player);
  side.mem.write32(kCar + 0xC4Cu, rng.below(8));
  side.mem.write32(kCar + 0xC50u, rng.below(3));
  static const float levels[] = {-1.0f, 0.0f, 0.5f, 1.0f, 3.0f};
  side.mem.write32(kCar + 0xD64u, f32_bits(levels[rng.below(5)]));
  side.mem.write32(kCar + 0xCA8u, f32_bits(static_cast<float>(rng.below(40))));
  side.mem.write32(kCar + 0xC44u, rng.below(3));
  setGlobal(side, -0x7D2C, f32_bits(0.5f));
  setGlobal(side, -0x7D28, f32_bits(20.0f));
  side.mem.write32(0x1DBFCFCu, rng.below(5));
  static const std::uint32_t firstBytes[] = {0u, 2u, 0x80u, 5u};
  const std::uint32_t record = 0x1DE0EF0u + player * 0x2Cu;
  side.mem.write32(record, (rng.u32() & 0xFFFF00FFu) | (firstBytes[rng.below(4)] << 8));
  static const std::uint32_t ramps[] = {0, 5, 8, 0x70, 0xB0, 0xB8, 0xC0, 0xE0, 0xF0, 0xFF, 0x100};
  side.mem.write32(record + 0x28u, ramps[rng.below(11)]);
}
void quadFrameFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x2000u);
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x400u);
  SET_GPR_U32(&side.ctx, 6, kWindow + 0x600u);
  side.mem.write32(kWindow + 0x2038u, rng.below(6));
  side.mem.write32(kWindow + 0x203Cu, rng.below(6));
  setGlobal(side, -0x7B40, f32_bits(0.01f * static_cast<float>(1 + rng.below(10))));
}

// The set-up (setup-and-seed.md 12, batch S1). The second stream's seed is any word.
void secondStreamSeedFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, rng.u32());
}
// The mode of a race: the demo's, the one the world record starts at zero for, or any other small word.
void worldStartFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  static const std::uint32_t modes[] = {0, 8, 1, 5, 2};  // the words a writer produces (core/race_mode.h): the port refuses 7, 9 and the rest
  SET_GPR_U32(&side.ctx, 4, modes[rng.below(5)]);
}
// The limit of a race in ticks (a ten-minute race, a thirty-minute one, small and negative words) and the length of a tick.
void raceClockFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  static const std::int32_t limits[] = {0, 35999, 107999, 1, -1, 60, 1234567};
  SET_GPR_U32(&side.ctx, 4, static_cast<std::uint32_t>(limits[rng.below(7)]));
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
}
// The cars of the race: up to four, each at its own place in the window (a car is 0xEE0 bytes), listed in the hub.
void engageClutchesFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 1 + rng.below(4);
  side.mem.write32(0x1DBFD14u, rng.below(8) == 0 ? (rng.coin() ? 0u : 0xFFFFFFFFu) : count);  // none, or a negative count
  for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(0x1DBFD54u + 4 * i, kWindow + 0xF00u * i);
}

// The words of the work record the original writes and nothing reads, which the port does not write (uncompared_scratch.h): the record is at the window's +0x3000
// for the sort (carOrderFixup) and +0x2000 for the neighbours (raceListFixup).
constexpr MaskedRange kOrderUncompared[] = {{kWindow + 0x3000u, kUncomparedScratchBytes}};
constexpr MaskedRange kNeighbourUncompared[] = {{kWindow + 0x2000u, kUncomparedScratchBytes}};

}  // namespace

bool raceShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x211a88:
      *shape = {.fixup = &secondStreamSeedFixup}; return true;
    case 0x213bc0:
      *shape = {.fixup = &worldStartFixup, .regions = {{{0x1DC0130, 0x20}}}}; return true;
    case 0x214700:
      *shape = {.fixup = &raceClockFixup, .result_gprs = 1u << 2}; return true;
    case 0x2042f0:
      *shape = {.fixup = &engageClutchesFixup}; return true;
    case 0x216920:
      *shape = {.fixup = &carSnapshotFixup, .moderate_span = 6}; return true;
    case 0x217420:
      *shape = {.fixup = &excursionMarkFixup, .moderate_span = 6, .regions = {{{0x1E36940, 0x240}}}}; return true;
    case 0x2990c8:
      *shape = {.fixup = &ringPairFixup}; return true;
    case 0x20c840:
      *shape = {.fixup = &carListFixup}; return true;
    case 0x255e68:
      *shape = {.fixup = &tablePointerFixup}; return true;
    case 0x20f4c8:
      *shape = {.fixup = &padChannelFixup, .regions = {{{0x368380, 0x240}}}}; return true;
    case 0x20fc80:
      *shape = {.fixup = &padInputFixup, .result_gprs = 1u << 2, .regions = {{{0x368380, 0x240}}}}; return true;
    case 0x20fde8:
      *shape = {.fixup = &axisFixup, .result_gprs = 1u << 2}; return true;
    case 0x20fe78:
      *shape = {.fixup = &padSteeringFixup, .result_gprs = 1u << 2, .regions = {{{0x368380, 0x240}}}}; return true;
    case 0x20ffa8:
      *shape = {.fixup = &padControlsFixup, .entry_pc = 0x20FFA8, .regions = {{{0x368380, 0x240}, {0x1DBFAF0, 0x180}, {0x1DC0B70, 0x20}}}};
      return true;
    case 0x203f78:
      *shape = {.fixup = &padRequestFixup, .regions = {{{0x368380, 0x240}}}}; return true;
    case 0x20c890:
      *shape = {.fixup = &carOrderFixup, .regions = {{{0x1DC0B84, 0x40}}}, .masked = kOrderUncompared, .masked_count = std::size(kOrderUncompared)}; return true;
    case 0x229138:
      *shape = {.fixup = &markSlotFixup, .regions = {{{0x1DE1480, 0x800}, {0x1DE3C80, 0x800}}}}; return true;
    case 0x215758:
      *shape = {.fixup = &rankFixup, .regions = {{{0x1DC0AA0, 0x80}}}}; return true;
    case 0x2158d8:
      *shape = {.fixup = &neighboursFixup, .masked = kNeighbourUncompared, .masked_count = std::size(kNeighbourUncompared)}; return true;
    case 0x215bd8:
      *shape = {.fixup = &allNeighboursFixup, .masked = kNeighbourUncompared, .masked_count = std::size(kNeighbourUncompared)}; return true;
    case 0x2289f8:
      *shape = {.fixup = &statusSlotsFixup, .regions = {{{0x1DE0EF0, 0xF90}, {0x1DE3C40, 0xA40}}}}; return true;
    case 0x203df0:
      *shape = {.fixup = &playerFlagsFixup, .regions = {{{0x1DE0EF0, 0xB0}}}}; return true;
    case 0x20b270:
      *shape = {.fixup = &quadFrameFixup, .moderate_span = 20}; return true;
    default: return false;
  }
}

// The functions of this group that hold more entries than the first: the case of the `index`th of them (from 0), run after the first.
bool raceExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape) {
  if (address == 0x229138 && index == 0) {
    *shape = {.fixup = &trailLevelsFixup, .entry_pc = 0x229168, .regions = {{{0x1DE1440, 0xA40}, {0x1DE3C40, 0xA40}}}};
    return true;
  }
  return false;
}

}  // namespace kamata::v1::v0case
