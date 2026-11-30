#pragma once
// A hash of what this build's arithmetic does (plan 6.1, 7.1), recorded in the
// replay header. It is a hash of results over fixed inputs, not of source
// text: the same code compiled with a fused multiply-add, or run with
// denormals flushed to zero, gives another value, so a replay recorded by one
// build is refused by a build whose float behaviour differs.
//
// It speaks for the translation units of this library: `src/sim` and the
// tools get the same flags from `kamata_sim_target`, but their object code is
// not hashed. Operations are plain C++ expressions; the compiler is trusted
// not to fold them differently from how it compiles the same expression with
// runtime operands, which the test over an AVX2 copy exercises.
//
// The plain operations are covered now. Each helper and each of the game's
// maths functions that joins `src/core` adds its own probe to the fingerprint
// in the same change, and the stored value in the tests moves with it.
#include <cstdint>

namespace kamata::core {

std::uint64_t mathsFingerprint();

}  // namespace kamata::core
