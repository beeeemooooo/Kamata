// src/core/convert.h and atan_table.h: the saturating truncation, and the branches of the table arctangent with a synthetic
// table (entry i = i / 16383), so each result is worked out by hand. The comparison with the game's own code and table is
// the V0 test and the lockstep.
#include <bit>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/atan_table.h"
#include "core/convert.h"

using namespace kamata::core;

namespace {

float entry(std::int32_t i) { return static_cast<float>(i) / 16383.0f; }

void testTruncate() {
  CHECK(truncateToInt32(1.9f) == 1 && truncateToInt32(-1.9f) == -1 && truncateToInt32(0.0f) == 0);
  CHECK(truncateToInt32(2147483520.0f) == 2147483520);                   // the largest float below 2^31
  CHECK(truncateToInt32(2147483648.0f) == INT32_MAX);                    // 2^31 saturates
  CHECK(truncateToInt32(-2147483648.0f) == INT32_MIN);
  CHECK(truncateToInt32(1e30f) == INT32_MAX && truncateToInt32(-1e30f) == INT32_MIN);
  CHECK(truncateToInt32(std::bit_cast<float>(0x7F800000u)) == INT32_MAX);  // Inf
  CHECK(truncateToInt32(std::bit_cast<float>(0xFFC00000u)) == INT32_MIN);  // a NaN with the sign bit set
}

void testNonFinite() {
  // Ours: an index outside the table is clamped to its last entry instead of reading past it.
  const float inf = std::bit_cast<float>(0x7F800000u);
  CHECK(atan2FromTable(inf, inf, entry) == kHalfPi - entry(16383));
  CHECK(atan2FromTable(1.0f, inf, entry) == entry(0));
}

void testAxes() {
  CHECK(atan2FromTable(1.0f, 0.0f, entry) == kHalfPi);
  CHECK(atan2FromTable(-1.0f, 0.0f, entry) == -kHalfPi);
  CHECK(atan2FromTable(0.0f, 0.0f, entry) == 0.0f);
  CHECK(atan2FromTable(0.0f, 2.0f, entry) == 0.0f);
  CHECK(atan2FromTable(0.0f, -2.0f, entry) == std::bit_cast<float>(0x40490FDBu));
}

void testQuadrants() {
  const float pi = std::bit_cast<float>(0x40490FDBu);
  // |y| < |x|: index of 16383 * (y / x) = 8191
  CHECK(atan2FromTable(1.0f, 2.0f, entry) == entry(8191));
  CHECK(atan2FromTable(-1.0f, 2.0f, entry) == -entry(8191));
  CHECK(atan2FromTable(1.0f, -2.0f, entry) == pi - entry(8191));
  CHECK(atan2FromTable(-1.0f, -2.0f, entry) == -(pi - entry(8191)));
  // |y| >= |x|: index of 16383 * (x / y)
  CHECK(atan2FromTable(2.0f, 1.0f, entry) == kHalfPi - entry(8191));
  CHECK(atan2FromTable(2.0f, -1.0f, entry) == entry(8191) + kHalfPi);
  CHECK(atan2FromTable(-2.0f, 1.0f, entry) == -(kHalfPi - entry(8191)));
  // a negative ratio uses the magnitude of the index
  CHECK(atan2FromTable(1.0f, -4.0f, entry) == pi - entry(4095));
  CHECK(atan2FromTable(3.0f, 3.0f, entry) == kHalfPi - entry(16383));     // equal magnitudes take the second branch
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runAtanTableUnit() {
  testTruncate();
  testAxes();
  testNonFinite();
  testQuadrants();
  std::printf(g_failures ? "%d check(s) failed\n" : "atan table tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
