#pragma once
// The game's boot executable as the loader reads its data: the file-backed bytes of its loadable segments, addressed by the virtual
// address the game's code uses (docs/formats/EXECUTABLE.md). No execution, no memory model: a word at an address is a word of the file.
//
// Only bytes the file holds can be read. The part of a segment past its file size (what the game's boot code writes) is refused by
// address, never read as zero, so a word that is not in the file is found at its first use.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"
#include "core/vec4.h"

namespace kamata::assets {

class ExecutableImage {
 public:
  // Takes the bytes of the file and reads its program headers. Fails, saying what is wrong: not an ELF file, not 32-bit little-endian MIPS,
  // a program header that is not where the header says, a loadable segment that reaches past the file or overlaps another, or none.
  static core::Outcome<ExecutableImage> parse(std::vector<std::uint8_t> file);

  // The `bytes` bytes the file holds at `address`, or an empty span when no one segment holds them all.
  std::span<const std::uint8_t> bytesAt(std::uint32_t address, std::uint32_t bytes) const;

 private:
  struct Segment {
    std::uint32_t address = 0;     // the virtual address of the first byte
    std::uint32_t fileOffset = 0;  // where the file holds it
    std::uint32_t fileBytes = 0;   // how many bytes the file holds
    std::uint32_t memoryBytes = 0; // how many bytes the game maps there: the file's, then what its boot code writes
  };
  std::vector<std::uint8_t> file_;
  std::vector<Segment> segments_;
};

// Reads the image field by field (a read at an address wraps like the game's 32-bit arithmetic and is refused, since no segment holds it). The first read the image cannot answer is remembered with its address, every later read returns zero,
// and `status()` says which: a loader reads a whole table and checks once, as `core::ByteReader` does.
class ImageReader {
 public:
  explicit ImageReader(const ExecutableImage& image) : image_(image) {}

  std::uint8_t u8(std::uint32_t address) { return static_cast<std::uint8_t>(take(address, 1)); }
  std::uint16_t u16(std::uint32_t address) { return static_cast<std::uint16_t>(take(address, 2)); }
  std::uint32_t u32(std::uint32_t address) { return take(address, 4); }
  std::int32_t s32(std::uint32_t address) { return static_cast<std::int32_t>(take(address, 4)); }
  float f32(std::uint32_t address);
  core::Vec4 vec4(std::uint32_t address);

  // Whether every read so far was answered; otherwise the first one that was not.
  core::Status status() const;

 private:
  std::uint32_t take(std::uint32_t address, std::uint32_t bytes);

  const ExecutableImage& image_;
  bool failed_ = false;
  std::uint32_t failedAddress_ = 0, failedBytes_ = 0;
};

}  // namespace kamata::assets
