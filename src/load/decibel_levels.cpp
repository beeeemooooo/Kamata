#include "load/decibel_levels.h"

#include <string>

namespace kamata::load {
namespace {

constexpr std::size_t kCentre = 12;      // the step that holds the base level
constexpr std::uint32_t kBits = 30;      // the search is for the value times 2^30: the whole and the fraction after it
constexpr std::uint64_t kTop = 1ull << 48;  // above any value times 2^30 (65535 * 10^(3/20) is under 2^17, times 2^30 under 2^47)
constexpr std::int32_t kMaxBase = 0xFFFF;

// An unsigned integer of 1,024 bits: n^20 with n under 2^48 is under 2^960, times 10^11 under 2^997.
using Wide = std::array<std::uint32_t, 32>;

Wide wide(std::uint64_t value) {
  Wide w{};
  w[0] = static_cast<std::uint32_t>(value);
  w[1] = static_cast<std::uint32_t>(value >> 32);
  return w;
}

Wide mul(const Wide& a, const Wide& b) {
  Wide out{};
  for (std::size_t i = 0; i < out.size(); ++i) {
    std::uint64_t carry = 0;
    for (std::size_t j = 0; i + j < out.size(); ++j) {
      const std::uint64_t cur = out[i + j] + static_cast<std::uint64_t>(a[i]) * b[j] + carry;
      out[i + j] = static_cast<std::uint32_t>(cur);
      carry = cur >> 32;
    }
  }
  return out;
}

bool atMost(const Wide& a, const Wide& b) {
  for (std::size_t i = a.size(); i-- > 0;)
    if (a[i] != b[i]) return a[i] < b[i];
  return true;
}

Wide power20(std::uint64_t x) {
  const Wide x1 = wide(x), x2 = mul(x1, x1), x4 = mul(x2, x2), x5 = mul(x4, x1), x10 = mul(x5, x5);
  return mul(x10, x10);
}

// floor(base * 10^(+-k/20) * 2^30), k from 1 to 11: the largest m for which m^20 (* 10^k) is within the bound.
std::uint64_t scaledValue(std::int32_t base, std::uint32_t k, bool up) {
  std::uint64_t tenPower = 1;
  for (std::uint32_t i = 0; i < k; ++i) tenPower *= 10;
  const Wide scaledBase = mul(power20(static_cast<std::uint64_t>(base)), power20(1ull << kBits)), ten = wide(tenPower);
  const Wide bound = up ? mul(scaledBase, ten) : scaledBase;
  std::uint64_t low = 0, high = kTop;  // low is within the bound, high is not
  while (high - low > 1) {
    const std::uint64_t mid = low + (high - low) / 2;
    const Wide m20 = power20(mid);
    const bool within = up ? atMost(m20, bound) : atMost(mul(m20, ten), bound);
    (within ? low : high) = mid;
  }
  return low;
}

// One step, `k` decibels from the base; refused when the value lies within a relative 2^-30 of a whole number.
core::Outcome<std::uint16_t> step(std::int32_t base, std::uint32_t k, bool up) {
  const std::uint64_t scaled = scaledValue(base, k, up), whole = scaled >> kBits, fraction = scaled & ((1ull << kBits) - 1);
  if (fraction <= whole + 1 || (1ull << kBits) - fraction <= whole + 1) {
    return core::Outcome<std::uint16_t>::failure("a sound level lies too near a whole number to be cut as the game's rounding would (base " + std::to_string(base) + ", " + std::to_string(k) + (up ? " decibels up)" : " decibels down)"));
  }
  return core::Outcome<std::uint16_t>::success(static_cast<std::uint16_t>(whole > 0xFFFF ? 0xFFFF : whole));
}

}  // namespace

core::Outcome<std::array<std::uint16_t, sim::kLevelSteps>> decibelLevels(std::int32_t base) {
  using Result = core::Outcome<std::array<std::uint16_t, sim::kLevelSteps>>;
  if (base < 0 || base > kMaxBase) return Result::failure("a sound level's base " + std::to_string(base) + " is not a halfword");
  std::array<std::uint16_t, sim::kLevelSteps> steps{};
  steps[kCentre] = static_cast<std::uint16_t>(base);
  if (base == 0) return Result::success(steps);  // zero stays zero
  for (std::size_t s = 1; s < kCentre; ++s) {
    const auto down = step(base, static_cast<std::uint32_t>(kCentre - s), false);
    if (!down.ok()) return Result::failure(down.error);
    steps[s] = down.value;
  }
  for (std::size_t s = kCentre + 1; s < sim::kLevelSteps; ++s) {
    const auto up = step(base, static_cast<std::uint32_t>(s - kCentre), true);
    if (!up.ok()) return Result::failure(up.error);
    steps[s] = up.value;
  }
  return Result::success(steps);
}

}  // namespace kamata::load
