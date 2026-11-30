#include "core/maths_fingerprint.h"

#include <bit>
#include <cmath>
#include <cstddef>

#include "core/hash.h"

namespace kamata::core {
namespace {

static_assert(std::endian::native == std::endian::little, "the fingerprint folds values as little-endian bytes");

constexpr std::uint32_t kExponentBias = 127;
constexpr std::uint32_t kExponentSpan = 24;

// splitmix64 (Vigna, public domain): a fixed, portable stream of operand bits.
class OperandStream {
 public:
  std::uint64_t next() {
    state_ += 0x9E3779B97F4A7C15ull;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }

  // A finite float with a binary exponent in [-kExponentSpan, kExponentSpan]
  // and either sign, so products and quotients stay finite and normal.
  float operand() {
    const std::uint64_t r = next();
    const std::uint32_t mantissa = static_cast<std::uint32_t>(r) & 0x007FFFFFu;
    const std::uint32_t exponent =
        kExponentBias - kExponentSpan + static_cast<std::uint32_t>((r >> 32) % (2u * kExponentSpan + 1u));
    const std::uint32_t sign = static_cast<std::uint32_t>(r >> 63) << 31;
    return std::bit_cast<float>(sign | (exponent << 23) | mantissa);
  }

 private:
  std::uint64_t state_ = 0x4B414D4154410001ull;
};

// Fixed operands. The first two: a fused multiply-add and a separate multiply
// and add differ (a * b is 1 - 2^-46 exactly, which rounds to 1 before the
// add). The last two: a subnormal result and a subnormal operand.
constexpr float kFusionTriples[][3] = {
    {std::bit_cast<float>(0x3F800001u), std::bit_cast<float>(0x3F7FFFFEu), -1.0f},
    {std::bit_cast<float>(0x3F800001u), std::bit_cast<float>(0x3F800001u), -1.0f},
    {std::bit_cast<float>(0x00800001u), 0.5f, std::bit_cast<float>(0x00000003u)},
    {std::bit_cast<float>(0x00000007u), 1.0f, std::bit_cast<float>(0x00800000u)},
};

class Folder {
 public:
  void add(float f) { add(std::bit_cast<std::uint32_t>(f)); }
  void add(std::uint32_t v) { hash_ = fnv1a64(&v, sizeof v, hash_); }
  std::uint64_t hash() const { return hash_; }

 private:
  std::uint64_t hash_ = kFnvOffset;
};

// Each line is one operation the simulation performs. Written as plain
// expressions, the way the game's code is: a contracting build changes them.
void probeArithmetic(Folder& folder, float a, float b, float c) {
  folder.add(a + b);
  folder.add(a - b);
  folder.add(a * b);
  folder.add(a / b);
  folder.add(a * b + c);
  folder.add(a * b - c);
  folder.add(c - a * b);
  folder.add(a * b + c * a);
  folder.add(std::sqrt(std::fabs(a)));
  folder.add(static_cast<std::uint32_t>(static_cast<std::int32_t>(a * 0x1p-20f * 1000.0f)));
  folder.add(static_cast<float>(static_cast<std::int32_t>(b * 0x1p-20f * 4096.0f)));
  folder.add(static_cast<std::uint32_t>((a < b ? 1u : 0u) | (a == b ? 2u : 0u) | (a <= c ? 4u : 0u)));
}

}  // namespace

std::uint64_t mathsFingerprint() {
  Folder folder;
  for (const auto& t : kFusionTriples) probeArithmetic(folder, t[0], t[1], t[2]);

  OperandStream stream;
  constexpr std::size_t kSamples = 4096;
  for (std::size_t i = 0; i < kSamples; ++i) {
    const float a = stream.operand();
    const float b = stream.operand();
    const float c = stream.operand();
    probeArithmetic(folder, a, b, c);
  }
  return folder.hash();
}

}  // namespace kamata::core
