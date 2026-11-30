#pragma once
// SHA-256 (FIPS 180-4). The hash the stored texture table of the K2 oracle uses for decoded textures (docs/research/k2-oracle-dumps.md,
// 4); also usable wherever a content digest must be the standard one. Incremental: update() any number of times, then finish() once.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace kamata::core {

class Sha256 {
 public:
  Sha256();
  void update(std::span<const std::uint8_t> bytes);
  // The digest of everything given so far. The object is spent afterwards: start a new one for another message.
  std::array<std::uint8_t, 32> finish();

 private:
  void compress(const std::uint8_t* block);

  std::array<std::uint32_t, 8> state_;
  std::array<std::uint8_t, 64> pending_{};
  std::size_t pendingBytes_ = 0;
  std::uint64_t totalBytes_ = 0;
};

// 64 lowercase hex digits.
std::string toHex(const std::array<std::uint8_t, 32>& digest);

}  // namespace kamata::core
