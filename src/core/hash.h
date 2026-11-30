#pragma once
// Hashes for replay files and per-tick state (plan, section 7.1).
#include <cstddef>
#include <cstdint>
#include <string>

namespace kamata::core {

// FNV-1a, 64 bit. Chosen for being trivial to port and identical everywhere.
constexpr std::uint64_t kFnvOffset = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

std::uint64_t fnv1a64(const void* data, std::size_t size, std::uint64_t seed = kFnvOffset);

// A fast hash for lookups inside one process (finding the candidates of a map or a pool): eight bytes at a time, multiplied and folded. Its values are not stable across versions of the program and
// are never written to a file, printed as a digest or compared with a pinned value: use fnv1a64 for those. The bytes are read as the host stores them, so the value also differs between hosts.
std::uint64_t lookupHash64(const void* data, std::size_t size, std::uint64_t seed = 0);

// A hash as 16 lowercase hex digits, the way messages and tools print it.
std::string toHex16(std::uint64_t value);
// A number as lowercase hex digits with no padding, for messages ("50", not "0000000000000050").
std::string toHexNumber(std::uint64_t value);

}  // namespace kamata::core
