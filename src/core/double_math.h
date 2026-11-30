#pragma once
// The game's double arithmetic: the PS2 has no double precision unit, so the game links a soft-float library (libgcc's behaviour,
// assumed from its helper structure; about 550 instructions with its unpack and pack helpers) for the conversions and the four
// operations on `double` (0x2D2DD0 widen, 0x2D1A70 narrow, 0x2D11D8 add, 0x2D1298 multiply, 0x2D1550 divide). It computes the IEEE 754
// results, so on the host the four operations are the operators of `double`, used where the kernels need them (a comment cites the
// addresses), and the conversions are `widen` and `narrow`. Measured scope: V0 compares each of the six with the generated library
// on 20,000 doubles with exponents within 2^-40 .. 2^40 (the float arguments come from the harness's moderate domain) and finds no
// difference; denormals, infinities and overflow have not been fed to it, and a NaN only through 0x2CBC88's error value (see
// `narrow`); debt row in docs/ARCHITECTURE.md. Pure functions.
#include <bit>

namespace kamata::core {

inline double widen(float value) { return static_cast<double>(value); }

// The library packs a NaN its own way: the maths library's error value, the NaN 0x7FF8000000000000, comes back as 0x7FB00000 (seen by
// V0 through 0x2CBC88). The other payloads of a NaN are not measured; they get the same pattern. The bits are a signalling NaN on an
// IEEE host, so nothing may compute with the result: a host operation would quiet it.
inline float narrow(double value) {
  if (value != value) return std::bit_cast<float>(0x7FB00000u);
  return static_cast<float>(value);
}

}  // namespace kamata::core
