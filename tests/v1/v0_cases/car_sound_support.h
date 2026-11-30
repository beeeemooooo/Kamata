#pragma once
// What the V0 cases of the cars' sound share (v0_case_car_sound.cpp, v0_case_car_effects.cpp): small float and memory helpers, the sound records and the engine rows' addresses, and
// the recorder the voice start (0x2963F0) is replaced by.
#include "core/atan.h"
#include "core/atan_polynomial.h"
#include "v0_case.h"

namespace kamata::v1::v0case {

// A float in [low, high] in steps of a thousandth of the span.
inline float within(Rng& rng, float low, float high) { return low + (high - low) * static_cast<float>(rng.below(1001)) / 1000.0f; }

inline void setFloat(Side& side, std::uint32_t address, float value) { side.mem.write32(address, f32_bits(value)); }
inline void setRegister(Side& side, unsigned n, float value) { side.ctx.f[n] = f32_from_bits(f32_bits(value)); }

// A halfword of guest memory, the bytes beside it untouched.
inline void writeHalf(Side& side, std::uint32_t address, std::uint32_t value) {
  writeByte(side, address, value);
  writeByte(side, address + 1, value >> 8);
}

// The voice start (0x2963F0) as a recorder that keeps every call of the window: the count at kStartsLog, then the seven registers of each (at most 40 calls).
inline constexpr std::uint32_t kStartsLog = kWindow + 0x3000u;
inline void recordVoiceStarts(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t count = runtime->guestLoad<std::uint32_t>(rdram, kStartsLog);
  if (count < 40u)
    for (unsigned n = 0; n < 7; ++n) runtime->guestStore<std::uint32_t>(rdram, kStartsLog + 4u + 28u * count + 4u * n, GPR_U32(ctx, 4 + n));
  runtime->guestStore<std::uint32_t>(rdram, kStartsLog, count + 1u);
  SET_GPR_U32(ctx, 2, 0x2963F0u);
  ctx->pc = GPR_U32(ctx, 31);
}

inline constexpr std::uint32_t kCarSoundRecords = 0x1E36820u, kCarSoundRecordBytes = 0x90u, kPlayersRows = 0x311270u, kOthersRows = 0x311978u;

// The tables of the arctangent and the library's mode word (the game's data: 1, the X/Open mode), which 0x2CBB60 reads.
inline void arctangentFixup(Side& side) {
  for (unsigned i = 0; i < core::atan_detail::kHighBits.size(); ++i) side.mem.write32(0x330D78u + 4 * i, core::atan_detail::kHighBits[i]);
  for (unsigned i = 0; i < core::atan_detail::kLowBits.size(); ++i) side.mem.write32(0x330D88u + 4 * i, core::atan_detail::kLowBits[i]);
  for (unsigned i = 0; i < core::atan_detail::kCoefficientBits.size(); ++i) side.mem.write32(0x330D98u + 4 * i, core::atan_detail::kCoefficientBits[i]);
  side.mem.write32(0x331118u, 0x80000000u);
  side.mem.write32(0x331628u, 1u);
  side.mem.write32(0x3182CCu, kPointee + 0x400u);  // errno
}


// The game's pi and two pi, and the helpers the cars' V0 cases share: a constant now and then changed, the heading and pan constants, a place, and the hearing's constants.
inline constexpr float kPi = 3.14159274f, kTwoPi = 6.28318548f;

// A constant of the game, now and then changed, so that no comparison is decided by the constants' equality.
inline float constantOf(Rng& rng, float value, unsigned oneIn) { return rng.below(oneIn) == 0 ? value * within(rng, 0.5f, 1.5f) : value; }

// The constants of the heading and the pan: the game's (pi, then 2 pi five times).
inline void headingConstantsFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x6D24, f32_bits(constantOf(rng, kPi, 5)));
  for (const std::int32_t at : {-0x6D20, -0x6D1C, -0x6D18, -0x6D14, -0x6D10}) setGlobal(side, at, f32_bits(constantOf(rng, kTwoPi, 5)));
}

inline void placeFixup(Side& side, Rng& rng, std::uint32_t address) {
  setFloat(side, address, within(rng, -60.0f, 60.0f));
  setFloat(side, address + 4, within(rng, -10.0f, 10.0f));
  setFloat(side, address + 8, within(rng, -60.0f, 60.0f));
}

// The constants of 0x2A1748 (gp - 0x6D24 to - 0x6CE0: the game's values, now and then changed), the quad of the polynomial arctangent and the 512 words of pitch steps.
inline void hearingConstantsFixup(Side& side, Rng& rng) {
  arctangentFixup(side);
  headingConstantsFixup(side, rng);
  const float constants[] = {kTwoPi, kTwoPi, kTwoPi, kPi, kPi, kTwoPi, -kPi, kTwoPi, 339.0f, 339.0f, 28.44444f, 28.44444f};  // gp - 0x6D0C, then four bytes less each time
  for (unsigned i = 0; i < 12; ++i) setGlobal(side, -0x6D0C + static_cast<std::int32_t>(4 * i), f32_bits(constantOf(rng, constants[i], 6)));
  for (unsigned i = 0; i < 4; ++i) setFloat(side, 0x3124D0u + 4 * i, core::atan_polynomial_detail::kCoefficient[i]);
  for (unsigned i = 0; i < 512; ++i) side.mem.write32(0x310A70u + 4 * i, rng.below(8) == 0 ? rng.u32() : 22000 + i * 40 + rng.below(40));
}

}  // namespace kamata::v1::v0case
