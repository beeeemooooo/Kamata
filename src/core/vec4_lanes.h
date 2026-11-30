#pragma once
// The one-vertex operations of `vec4.h` over many vertices at once, as lanes: one float array for each of x, y, z, w, so that each function is a plain loop over unit-stride arrays that MSVC and clang-cl turn into vector
// instructions (no intrinsic: `cmake/CheckLayering.cmake` bans them here as in `sim` and `ui`). A lane does exactly what `core::transform`, `core::scale` and `core::add` do for one vertex, product by product and sum by sum in
// the same order, so every result is bit for bit the scalar function's; nothing here reorders a float operation or fuses two (the build forbids it: `/fp:precise`, `-ffp-contract=off`). The arrays a call names never
// overlap (`__restrict` says so: it is what lets the compiler prove the iterations independent). `tests/ui_character_skin_bits_test.cpp` checks the equivalence on random data, and built for AVX2 (which has a fused
// multiply-add) so that a contraction would fail it.
//
// The functions have internal linkage on purpose: each translation unit gets its own copy, built with its own flags (the AVX2 test copy must not be replaced by the linker with a plain one).
#include <cstddef>

namespace kamata::core {

// `core::transform(m, {x, y, z, w})` for one lane of the result: `((a * x + b * y) + c * z) + d * w`, where a, b, c, d are that lane's element of the matrix's four rows.
static inline void transformLane(float* __restrict out, const float* __restrict x, const float* __restrict y, const float* __restrict z, float a, float b, float c, float d, float w, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) out[i] = ((a * x[i] + b * y[i]) + c * z[i]) + d * w;
}

// `core::add` three times over four `core::scale`d vectors, `((r0 * w0 + r1 * w1) + r2 * w2) + r3 * w3`, for one lane.
static inline void blendLane(float* __restrict out, const float* __restrict r0, const float* __restrict r1, const float* __restrict r2, const float* __restrict r3, const float* __restrict w0, const float* __restrict w1,
                             const float* __restrict w2, const float* __restrict w3, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) out[i] = ((r0[i] * w0[i] + r1[i] * w1[i]) + r2[i] * w2[i]) + r3[i] * w3[i];
}

// `core::scale` of one lane, in place.
static inline void scaleLane(float* __restrict lane, float by, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) lane[i] = lane[i] * by;
}

}  // namespace kamata::core
