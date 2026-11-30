#pragma once
// The recorders the V0 cases of the loops over the cars (0x29E8C8, 0x29ED90, 0x29F990's body) register for the functions the loops call to make a car's sound: each keeps the call's
// registers (the integer arguments and the float ones the function takes; the hearing's two stack words too) in a log, and answers from a table of results the case fills, so that the
// loops are compared by what they ask and in what order, not by what the callees make of it. The hearing (0x2A1748) also writes the record's tail from its table, as the original's
// writes it. The same recorders are registered on both sides: the ported loop's thunk calls the registry as the generated one does.
#include "car_sound_support.h"
#include "v0_case.h"

namespace kamata::v1::v0case {

// The log: the count at +0 and a hash of every call's registers at +4 (the calls past the first 40 are in it too), then 0x40 bytes a call (the address, a0 to t3, f12 to f15, the two stack words); the results from +0x1000, 0x20 bytes a call: the answer in v0, then the
// hearing's pitch word, distance, pan, closing, view delta and offset.
inline constexpr std::uint32_t kCallLog = 0x180000u, kCallLogBytes = 0x1800u, kCallEntry = 0x40u, kCallEntries = 40u, kCallResults = kCallLog + 0x1000u, kCallResultBytes = 0x20u;
inline constexpr std::uint32_t kHearing = 0x2A1748u;

template <std::uint32_t Address, unsigned Ints, unsigned Floats>
void recordCall(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t count = runtime->guestLoad<std::uint32_t>(rdram, kCallLog);
  const std::uint32_t result = kCallResults + kCallResultBytes * (count % kCallEntries);
  std::uint32_t hash = runtime->guestLoad<std::uint32_t>(rdram, kCallLog + 4u);
  const auto fold = [&hash](std::uint32_t word) { hash = hash * 31u + word; };
  const std::uint32_t at = kCallLog + 0x10u + kCallEntry * count;
  const bool kept = count < kCallEntries;
  const auto keep = [&](std::uint32_t offset, std::uint32_t word) {
    fold(word);
    if (kept) runtime->guestStore<std::uint32_t>(rdram, at + offset, word);
  };
  keep(0, Address);
  for (unsigned n = 0; n < Ints; ++n) keep(4u + 4u * n, GPR_U32(ctx, 4 + n));
  for (unsigned n = 0; n < Floats; ++n) keep(0x24u + 4u * n, f32_bits(ctx->f[12 + n]));
  if (Address == kHearing) {
    keep(0x34u, runtime->guestLoad<std::uint32_t>(rdram, GPR_U32(ctx, 29)));
    keep(0x38u, runtime->guestLoad<std::uint32_t>(rdram, GPR_U32(ctx, 29) + 8u));
  }
  runtime->guestStore<std::uint32_t>(rdram, kCallLog + 4u, hash);
  runtime->guestStore<std::uint32_t>(rdram, kCallLog, count + 1u);
  if (Address == kHearing) {
    const auto word = [&](unsigned n) { return runtime->guestLoad<std::uint32_t>(rdram, result + 4u * n); };
    runtime->guestStore<std::uint32_t>(rdram, GPR_U32(ctx, 8), word(1));   // t0: the pitch word
    runtime->guestStore<std::uint32_t>(rdram, GPR_U32(ctx, 9), word(2));   // t1: the distance
    runtime->guestStore<std::uint32_t>(rdram, GPR_U32(ctx, 10), word(3));  // t2: the pan
    runtime->guestStore<std::uint32_t>(rdram, GPR_U32(ctx, 11), word(4));  // t3: the closing speed
    runtime->guestStore<std::uint32_t>(rdram, runtime->guestLoad<std::uint32_t>(rdram, GPR_U32(ctx, 29)), word(5));
    runtime->guestStore<std::uint32_t>(rdram, runtime->guestLoad<std::uint32_t>(rdram, GPR_U32(ctx, 29) + 8u), word(6));
  }
  SET_GPR_U32(ctx, 2, runtime->guestLoad<std::uint32_t>(rdram, result));
  ctx->pc = GPR_U32(ctx, 31);
}

// The recorders for the functions the loops call to make a car's sound, on one side.
inline void registerLoopRecorders(Side& side) {
  side.runtime.registerFunction(kHearing, &recordCall<kHearing, 8, 2>);
  side.runtime.registerFunction(0x29AC38u, &recordCall<0x29AC38u, 6, 3>);
  side.runtime.registerFunction(0x29DE90u, &recordCall<0x29DE90u, 1, 0>);
  side.runtime.registerFunction(0x29C2C8u, &recordCall<0x29C2C8u, 5, 1>);
  side.runtime.registerFunction(0x29C488u, &recordCall<0x29C488u, 5, 1>);
  side.runtime.registerFunction(0x29D850u, &recordCall<0x29D850u, 2, 0>);
  side.runtime.registerFunction(0x29D3C8u, &recordCall<0x29D3C8u, 2, 0>);
  side.runtime.registerFunction(0x29D150u, &recordCall<0x29D150u, 2, 0>);
  side.runtime.registerFunction(0x29CB88u, &recordCall<0x29CB88u, 1, 0>);
  side.runtime.registerFunction(0x29C700u, &recordCall<0x29C700u, 2, 0>);
  side.runtime.registerFunction(0x29CE10u, &recordCall<0x29CE10u, 2, 0>);
  side.runtime.registerFunction(0x29E6B8u, &recordCall<0x29E6B8u, 1, 0>);
  side.runtime.registerFunction(0x29E6E8u, &recordCall<0x29E6E8u, 1, 0>);
}

}  // namespace kamata::v1::v0case
