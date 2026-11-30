// core::lookupHash64, the fast hash for in-process lookups: every length (the tail of up to seven bytes included) and every byte counts, the seed counts, equal bytes give equal values wherever they lie.
// Nothing pins its values: they are not stable across versions, which is the point of keeping it apart from fnv1a64.
#include <cstdint>
#include <cstdio>
#include <set>
#include <vector>

#include "check.h"
#include "core/hash.h"

using namespace kamata::core;

int g_failures = 0;

int main() {
  std::vector<std::uint8_t> bytes(96);
  for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>(i * 37 + 11);

  std::set<std::uint64_t> seen;
  for (std::size_t size = 0; size <= 40; ++size) {
    const std::uint64_t h = lookupHash64(bytes.data(), size);
    CHECK(seen.insert(h).second);                              // every length gives its own value
    CHECK(h == lookupHash64(bytes.data(), size));              // and the same value again
    CHECK(h != lookupHash64(bytes.data(), size, 1));           // the seed counts
    std::vector<std::uint8_t> shifted(size + 3);               // equal bytes at another address and alignment
    for (std::size_t i = 0; i < size; ++i) shifted[i + 3] = bytes[i];
    CHECK(h == lookupHash64(shifted.data() + 3, size));
    for (std::size_t i = 0; i < size; ++i) {                   // every byte counts, in the words and in the tail
      std::vector<std::uint8_t> changed(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size));
      changed[i] ^= 0x40;
      CHECK(lookupHash64(changed.data(), size) != h);
    }
  }
  // Chaining as internCarTexture does: the size first, then the data, the first hash as the seed of the second.
  const std::uint32_t size[2] = {4, 8};
  const std::uint64_t first = lookupHash64(size, sizeof size);
  CHECK(lookupHash64(bytes.data(), 32, first) != lookupHash64(bytes.data(), 32));
  if (g_failures == 0) std::printf("core lookup hash tests OK\n");
  return g_failures == 0 ? 0 : 1;
}
