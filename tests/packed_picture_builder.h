#pragma once
// Made-up packed pictures for the disc-free tests of the picture readers and their users (assets_ending_pictures_unit, host_ending_picture_fill_unit): a GIF stream that uploads rectangles, the DMA chain that
// carries it, 4-bit images and palettes, and the game's packed form of a chain written as literals. No byte of the game is in any of it.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace kamata::assets::test {

inline void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline void put64(std::vector<std::uint8_t>& out, std::uint64_t v) {
  put32(out, static_cast<std::uint32_t>(v));
  put32(out, static_cast<std::uint32_t>(v >> 32));
}

// A stream of GIF packets that uploads rectangles into the chip's memory.
struct GifBuilder {
  std::vector<std::uint8_t> bytes;
  void registers(const std::vector<std::pair<std::uint64_t, unsigned>>& writes) {
    put64(bytes, writes.size() | std::uint64_t{1} << 60);
    put64(bytes, 0xE);
    for (const auto& [value, address] : writes) {
      put64(bytes, value);
      put64(bytes, address);
    }
  }
  void upload(std::uint32_t dbp, std::uint32_t dbw, std::uint32_t psm, std::uint32_t w, std::uint32_t h, const std::vector<std::uint8_t>& image) {
    registers({{std::uint64_t{dbp} << 32 | std::uint64_t{dbw} << 48 | std::uint64_t{psm} << 56, 0x50}, {0, 0x51}, {std::uint64_t{w} | std::uint64_t{h} << 32, 0x52}, {0, 0x53}});
    put64(bytes, image.size() / 16 | std::uint64_t{2} << 58);
    put64(bytes, 0);
    bytes.insert(bytes.end(), image.begin(), image.end());
  }
};

// The DMA chain a pack holds: one "cnt" block that carries `gif` to the GIF, and the closing "ret".
inline std::vector<std::uint8_t> dmaChain(const std::vector<std::uint8_t>& gif) {
  std::vector<std::uint8_t> chain;
  const std::uint32_t quadwords = static_cast<std::uint32_t>(gif.size() / 16);
  put32(chain, quadwords | 1u << 28);
  put32(chain, 0);
  put32(chain, 0);
  put32(chain, 0x51000000u | quadwords);
  chain.insert(chain.end(), gif.begin(), gif.end());
  put32(chain, 6u << 28);
  put32(chain, 0);
  put32(chain, 0);
  put32(chain, 0);
  return chain;
}

// A palette of 16 entries (8 by 2 words): the colour of index n is `seed + n` on each of red, green and blue.
inline std::vector<std::uint8_t> paletteImage(std::uint32_t seed) {
  std::vector<std::uint8_t> out;
  for (std::uint32_t n = 0; n < 16; ++n) put32(out, (0x80u << 24) | (seed + n) * 0x010101u);
  return out;
}

// The 4-bit image of w by h whose texel (x, y) is `value(x, y)`: two texels a byte, the first in the low half, padded to a quadword.
template <class F>
std::vector<std::uint8_t> texelImage(std::uint32_t w, std::uint32_t h, F value) {
  std::vector<std::uint8_t> out;
  for (std::uint32_t y = 0; y < h; ++y)
    for (std::uint32_t x = 0; x < w; x += 2) out.push_back(static_cast<std::uint8_t>(value(x, y) | value(x + 1, y) << 4));
  while (out.size() % 16 != 0) out.push_back(0);
  return out;
}

// The packed form of `bytes` the game's expander reads: every item a literal (a flag byte with k bits and its marker bit, then the literals, seven to a group), then a flag byte of 0.
inline std::vector<std::uint8_t> packedLiterals(const std::vector<std::uint8_t>& bytes) {
  std::vector<std::uint8_t> out = {3};   // the distance bits (no match is made)
  for (std::size_t at = 0; at < bytes.size(); at += 7) {
    const std::size_t count = std::min<std::size_t>(7, bytes.size() - at);
    out.push_back(static_cast<std::uint8_t>((1u << (count + 1)) - 1));
    out.insert(out.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(at + count));
  }
  out.push_back(0);
  return out;
}

}  // namespace kamata::assets::test
