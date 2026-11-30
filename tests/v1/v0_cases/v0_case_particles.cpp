// V0 cases of the ports of the particles and what asks for them: wheel and body particles, the dump timer, the excursion, the pulse target: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

// The car of these cases sits above the globals they read (up to gp - 0x5890, window + 0x236C, with the random state at window + 0x2014): a stage
// that reads the car record must not share a byte with them (simstate.md 7.5).
constexpr std::uint32_t kParticleCar = kWindow + 0x2400u;
constexpr std::uint32_t kSlotWords = 0x346A60u;  // the next free slot of each ring
// The regions the particle cases write: the end of the small ring with the start of the large one, and the end of the large ring with the slot words.
constexpr std::uint32_t kRingRegion = 0x33E7E0u, kRingRegionBytes = 0xB20u, kSlotRegion = 0x3467E0u, kSlotRegionBytes = 0x288u;
void particleEnvironment(Side& side, Rng& rng, std::uint32_t firstSmallSlot, std::uint32_t firstLargeSlot) {
  SET_GPR_U32(&side.ctx, 4, kParticleCar);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kSlotWords, firstSmallSlot);
  side.mem.write32(kSlotWords + 4u, firstLargeSlot);
  setGlobal(side, -0x5BEC, rng.u32());           // the random state
  setGlobal(side, -0x7A64, f32_bits(65536.0f));  // and the constant for its fractions
  setGlobal(side, -0x5890, rng.u32());           // the frame word
  const auto smallFloat = [&] { return f32_bits(0.1f * static_cast<float>(1 + rng.below(8))); };
  for (const std::int32_t offset : {-0x7B70, -0x7B6C, -0x7B68, -0x7B64, -0x7CD0, -0x7CCC, -0x7CC8, -0x7CC4}) setGlobal(side, offset, smallFloat());
  setGlobal(side, -0x590C, f32_bits(1.0f / 60.0f));
  setGlobal(side, -0x592C, 2 + rng.below(40));   // the node count
  setGlobal(side, -0x7C7C, f32_bits(static_cast<float>(rng.below(60))));  // the speed floor
  side.mem.write32(0x1DBFCF0u, rng.coin() ? 1u : 0u);
  for (std::uint32_t i = 0; i < 16; ++i) side.mem.write32(0x2E2330u + 4 * i, rng.u32());  // the tints, a row of four a kind
  for (std::uint32_t i = 0; i < 32; ++i) side.mem.write32(0x2E2370u + 4 * i, gen_float_bits(rng, Domain::Moderate));  // the spots
  static const std::int32_t selectors[] = {0, 1, -1, 2, -2, 5, -5, 8, -8};
  for (std::uint32_t row = 0; row < 4; ++row) {
    for (std::uint32_t i = 0; i < 4; ++i) side.mem.write32(0x2E2490u + row * 0x14u + 4 * i, static_cast<std::uint32_t>(selectors[rng.below(9)]));
    side.mem.write32(0x2E2490u + row * 0x14u + 0x10u, f32_bits(0.1f * static_cast<float>(rng.below(30))));
  }
  side.mem.write32(kParticleCar + 0x4B4u, rng.below(4));
  for (std::uint32_t i = 0; i < 3; ++i) side.mem.write32(kParticleCar + 0x460u + 4 * i, rng.u32());
  for (const std::uint32_t wheel : {2u, 3u}) {   // the wheels' atLimit words
    side.mem.write32(kParticleCar + wheel * 0x1E0u + 0x574u, rng.coin() ? 1u : 0u);
    side.mem.write32(kParticleCar + wheel * 0x1E0u + 0x578u, gen_float_bits(rng, Domain::Moderate));
  }
  side.mem.write32(kParticleCar + 0x930u, rng.coin() ? 1u : 0u);   // the rear wheels' atLimit words (0x206A18)
  side.mem.write32(kParticleCar + 0xB10u, rng.coin() ? 1u : 0u);
}
void wheelParticleFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 510 + rng.below(2), 382 + rng.below(2));
  SET_GPR_U32(&side.ctx, 5, 2 + rng.below(2));
  static const std::uint64_t burst[] = {0u, 1u, 1ull << 40};   // a 64-bit compare
  SET_GPR_U64(&side.ctx, 6, burst[rng.below(3)]);
}
void bodyParticleFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 510 + rng.below(2), 382);
  static const std::int32_t selectors[] = {1, -1, 2, -2, 5, -5, 8, -8};
  SET_GPR_S32(&side.ctx, 5, selectors[rng.below(8)]);
}
void bodyBurstFixup(Side& side, Rng& rng) { particleEnvironment(side, rng, 480 + rng.below(12), 382); }
void dumpTimerFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 480 + rng.below(12), 382);
  static const float clutch[] = {0.0f, 0.2f, 0.4f, 0.6f, 0.9f, 1.0f};
  static const float timer[] = {-1.0f, -0.01f, 0.0f, 0.5f, 1.9f, 2.0f, 2.5f};
  side.mem.write32(kParticleCar + 0xD04u, f32_bits(clutch[rng.below(6)]));
  side.mem.write32(kParticleCar + 0xD58u, f32_bits(timer[rng.below(7)]));
  const std::uint32_t allowed = rng.coin() ? 0u : 1u + rng.below(65535);  // the halfword at 0xD7E is the high half of the word at 0xD7C
  side.mem.write32(kParticleCar + 0xD7Cu, (allowed << 16) | (rng.u32() & 0xFFFFu));
}
void excursionFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 510 + rng.below(2), 382 + rng.below(2));
  side.mem.write32(kParticleCar + 0xEA0u, rng.below(4) == 0 ? 0u : 1u);
  side.mem.write32(kParticleCar + 0xEA4u, rng.below(40));
  side.mem.write32(kParticleCar + 0x1BCu, rng.below(40));
  const float duration = 0.5f + 0.25f * static_cast<float>(rng.below(8));
  side.mem.write32(kParticleCar + 0xEACu, f32_bits(duration));
  side.mem.write32(kParticleCar + 0xEA8u, f32_bits(duration * 0.25f * static_cast<float>(rng.below(5))));  // under, at and over the half
  side.mem.write32(kParticleCar + 0xEB0u, f32_bits(0.1f * static_cast<float>(rng.below(10))));
  side.mem.write32(kParticleCar + 0xE9Cu, f32_bits(0.1f * static_cast<float>(rng.below(10))));
  side.mem.write32(kParticleCar + 0xCA8u, f32_bits(static_cast<float>(rng.below(80))));
}
void pulseTargetFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 510 + rng.below(2), 382 + rng.below(2));
  static const float latchOn[] = {-2.0f, -0.5f, -0.2f, 0.2f};   // a negative total is under it, or not
  setGlobal(side, -0x7CD0, f32_bits(latchOn[rng.below(4)]));
  side.mem.write32(kParticleCar + 0xEC0u, rng.below(5) == 0 ? rng.below(3) : 1u);
  side.mem.write32(kParticleCar + 0xE48u, rng.below(6) == 0 ? 1u : 0u);
  side.mem.write32(kParticleCar + 0xE4Cu, rng.below(6) == 0 ? 1u : 0u);
  side.mem.write32(kParticleCar + 0x4B4u, rng.coin() ? 17u : rng.below(24));
  side.mem.write32(kParticleCar + 0x1B4u, rng.coin() ? 3u : rng.below(5));
  static const float turns[] = {-3.0f, -1.0f, -0.4f, -0.1f, 0.0f, 0.1f, 0.4f, 1.0f, 3.0f};
  side.mem.write32(kParticleCar + 0xE7Cu, f32_bits(turns[rng.below(9)]));
  side.mem.write32(kParticleCar + 0xE80u, f32_bits(turns[rng.below(9)]));
  side.mem.write32(kParticleCar + 0xEC4u, rng.below(2));
}
void wheelAskFixup(Side& side, Rng& rng) {
  particleEnvironment(side, rng, 480 + rng.below(12), 376 + rng.below(8));
  static const float speeds[] = {0.0f, 5.0f, 10.0f, 15.0f, 20.0f, 30.0f, 80.0f};  // two of them at the floors
  side.mem.write32(kParticleCar + 0xCA8u, f32_bits(speeds[rng.below(7)]));
  setGlobal(side, -0x7D34, f32_bits(10.0f));
  setGlobal(side, -0x7D30, f32_bits(20.0f));
  for (std::uint32_t wheel = 0; wheel < 4; ++wheel) {
    side.mem.write32(kParticleCar + 0x574u + wheel * 0x1E0u, rng.below(3));
    side.mem.write32(kParticleCar + 0x570u + wheel * 0x1E0u, rng.below(2));
  }
  side.mem.write32(kParticleCar + 0x1B0u, rng.coin() ? 0u : 1u + rng.below(3));
  side.mem.write32(kParticleCar + 0xE20u, rng.below(3) == 0 ? rng.below(3) : 1u);
}

// The spark slots (0x2A2CA0, 0x2A2CD8, 0x2A3920): eight records of 0x18D0 bytes from 0x01D9CAB0, outside the window, compared whole where
// the function writes them. The game's constants are at gp - 0x6CA0 to gp - 0x6C98; the C library's state is behind a pointer at 0x3182CC.
constexpr std::uint32_t kSparkTable = 0x1D9CAB0u, kSparkSlot = 0x18D0u, kSparkSlots = 8u, kSparkTableBytes = kSparkSlots * kSparkSlot;
constexpr std::uint32_t kLibraryRecord = kPointee + 0x100u;
void sparkSlotsInUse(Side& side, Rng& rng) {
  const std::uint32_t mode = rng.below(8);  // all busy now and then, otherwise each slot busy or free
  for (std::uint32_t slot = 0; slot < kSparkSlots; ++slot) {
    const bool busy = mode == 0 || rng.coin();
    const std::uint32_t header = rng.u32() & 0xFFFFFF00u;
    side.mem.write32(kSparkTable + slot * kSparkSlot, header | (busy ? 1u + rng.below(255) : 0u));
  }
}
void sparkEnvironment(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x6CA0, f32_bits(65535.0f));
  setGlobal(side, -0x6C9C, f32_bits(131070.0f));
  setGlobal(side, -0x6C98, f32_bits(0.05f * static_cast<float>(1 + rng.below(12))));
  side.mem.write32(0x3182CCu, kLibraryRecord);
  side.mem.write32(kLibraryRecord + 0x58u, rng.u32());
}
void sparkBurstFixup(Side& side, Rng& rng) {
  sparkEnvironment(side, rng);
  sparkSlotsInUse(side, rng);
}
void sparkFixup(Side& side, Rng& rng) {
  sparkEnvironment(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(kSparkSlots));
  SET_GPR_U32(&side.ctx, 5, rng.below(96));
}

// The sparks' trigger (0x203BD0): a car with a wait, wheels down, a speed and a node, the two spots of the course (outside the window,
// near the car's node now and then), the ring and the speed limit, and the environment of the burst it starts.
void sparkTriggerFixup(Side& side, Rng& rng) {
  sparkBurstFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kParticleCar);
  const std::uint32_t ring = 16 + rng.below(40);
  setGlobal(side, -0x592C, ring);
  setGlobal(side, -0x7D38, f32_bits(10.0f));
  side.mem.write32(kParticleCar + 0xC5Cu, rng.below(3) == 0 ? rng.below(4) : 0u);
  side.mem.write32(kParticleCar + 0xC40u, rng.below(5));
  side.mem.write32(kParticleCar + 0xCA8u, f32_bits(rng.below(4) == 0 ? 5.0f : 30.0f));
  const std::uint32_t node = rng.below(ring);
  side.mem.write32(kParticleCar + 0x1BCu, node);
  for (std::uint32_t spot = 0; spot < 2; ++spot) {
    const std::uint32_t at = 0x1E36810u + 0x70u * spot;
    side.mem.write32(at + 0xB50u, rng.below(3) == 0 ? 0u : 1u);
    side.mem.write32(at + 0xBA4u, (node + ring + rng.below(ring / 4 + 3) - ring / 8 - 1) % ring);
  }
}

}  // namespace

bool particlesShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x209140:
      *shape = {.fixup = &wheelParticleFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x2093a8:
      *shape = {.fixup = &bodyParticleFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x209568:
      *shape = {.fixup = &bodyBurstFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x209658:
      *shape = {.fixup = &dumpTimerFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x206a18:
      *shape = {.fixup = &excursionFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x205d38:
      *shape = {.fixup = &pulseTargetFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x203cf8:
      *shape = {.fixup = &wheelAskFixup, .moderate_span = 20, .regions = {{{kRingRegion, kRingRegionBytes}, {kSlotRegion, kSlotRegionBytes}}}}; return true;
    case 0x2a2ca0:
      *shape = {.fixup = &sparkSlotsInUse, .moderate_span = 20, .result_gprs = 1u << 2}; return true;
    case 0x203bd0:
      *shape = {.fixup = &sparkTriggerFixup, .moderate_span = 20, .regions = {{{kSparkTable, kSparkTableBytes}}}}; return true;
    case 0x2a2cd8:
      *shape = {.pointer_arguments = 2, .fixup = &sparkBurstFixup, .moderate_span = 20, .result_gprs = 1u << 2, .regions = {{{kSparkTable, kSparkTableBytes}}}};
      return true;
    case 0x2a3920:
      *shape = {.pointer_arguments = 4, .fixup = &sparkFixup, .moderate_span = 20, .result_gprs = 1u << 2, .regions = {{{kSparkTable, kSparkTableBytes}}}};
      return true;
    case 0x2d5f40:
      *shape = {.fixup = &sparkEnvironment, .moderate_span = 20, .result_gprs = 1u << 2}; return true;
    case 0x2a3910:
      *shape = {.pointer_arguments = 2}; return true;
    case 0x2a38f8:
      *shape = {.pointer_arguments = 3}; return true;
    case 0x2a3bc0:
      *shape = {.pointer_arguments = 2, .float_arguments = 1}; return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case
