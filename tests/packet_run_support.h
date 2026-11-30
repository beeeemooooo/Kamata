#pragma once
// What the tests of the art the game keeps as runs of packets share (the title's and the loading screen's): the packets of one image transfer to the chip, a palette's words, one 16-byte word. No byte of the
// game is in them. Needs `load_test_support.h` first (`load_test::put`).
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kamata::packet_test {

inline void word(std::vector<std::uint8_t>& out, std::uint64_t low, std::uint64_t high) {
  const std::size_t at = out.size();
  out.resize(at + 16, 0);
  load_test::put(out, at, low, 8);
  load_test::put(out, at + 8, high, 8);
}

// The packets of one transfer: four register writes, then the image data padded to whole words.
inline void transfer(std::vector<std::uint8_t>& out, std::uint32_t block, std::uint32_t mode, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t>& data,
              std::uint64_t direction = 0, std::uint32_t bufferUnits = 1) {
  word(out, (std::uint64_t{1} << 60) | 4, 0xE);   // four address-and-data pairs
  word(out, (std::uint64_t{block} << 32) | (std::uint64_t{bufferUnits} << 48) | (std::uint64_t{mode} << 56), 0x50);   // the buffer is `bufferUnits` units of 64 pixels wide: a width of 0 is refused
  word(out, (std::uint64_t{x} << 32) | (std::uint64_t{y} << 48), 0x51);
  word(out, std::uint64_t{width} | (std::uint64_t{height} << 32), 0x52);
  word(out, direction, 0x53);
  const std::size_t words = (data.size() + 15) / 16;
  word(out, (std::uint64_t{2} << 58) | words, 0);   // image data
  const std::size_t at = out.size();
  out.resize(at + words * 16, 0);
  for (std::size_t i = 0; i < data.size(); ++i) out[at + i] = data[i];
}

inline std::vector<std::uint8_t> palette(std::uint32_t entries, std::uint32_t base) {
  std::vector<std::uint8_t> data(entries * 4);
  for (std::uint32_t i = 0; i < entries; ++i) load_test::put(data, i * 4, base + i, 4);
  return data;
}

}  // namespace kamata::packet_test
