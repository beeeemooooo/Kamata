#pragma once
// What the loader's tests share: an ELF executable made from segments given in the test, in the layout of the game's (header, program headers, then each
// segment's bytes). No disc.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kamata::load_test {

struct SegmentSpec {
  std::uint32_t address = 0;
  std::vector<std::uint8_t> bytes;
  std::uint32_t memoryBytes = 0;  // 0: as many as the file holds
  std::uint32_t type = 1;         // PT_LOAD
};

void put(std::vector<std::uint8_t>& out, std::size_t at, std::uint64_t value, int bytes) {
  for (int i = 0; i < bytes; ++i) out[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (8 * i));
}

// An ELF file with the segments given, in the layout of the game's: header, program headers, then each segment's bytes.
std::vector<std::uint8_t> makeElf(const std::vector<SegmentSpec>& segments, std::uint16_t machine = 8, std::uint8_t elfClass = 1) {
  const std::size_t headers = 52 + 32 * segments.size();
  std::size_t total = headers;
  for (const SegmentSpec& s : segments) total += s.bytes.size();
  std::vector<std::uint8_t> file(total, 0);
  file[0] = 0x7F, file[1] = 'E', file[2] = 'L', file[3] = 'F', file[4] = elfClass, file[5] = 1, file[6] = 1;
  put(file, 16, 2, 2);
  put(file, 18, machine, 2);
  put(file, 28, 52, 4);  // e_phoff
  put(file, 42, 32, 2);
  put(file, 44, segments.size(), 2);
  std::size_t at = headers;
  for (std::size_t i = 0; i < segments.size(); ++i) {
    const SegmentSpec& s = segments[i];
    const std::size_t header = 52 + 32 * i;
    put(file, header + 0, s.type, 4);
    put(file, header + 4, at, 4);
    put(file, header + 8, s.address, 4);
    put(file, header + 12, s.address, 4);
    put(file, header + 16, s.bytes.size(), 4);
    put(file, header + 20, s.memoryBytes != 0 ? s.memoryBytes : s.bytes.size(), 4);
    for (std::size_t b = 0; b < s.bytes.size(); ++b) file[at + b] = s.bytes[b];
    at += s.bytes.size();
  }
  return file;
}

}  // namespace kamata::load_test
