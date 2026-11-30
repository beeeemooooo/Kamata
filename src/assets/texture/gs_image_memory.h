#pragma once
// The loader's own image of the graphics chip's local memory: a flat 4 MiB of bytes, zero at the start, read and written by pixel in
// the three storage modes of gs_address.h. It holds the textures a car's chains compose while they are decoded and is dropped with
// them (docs/formats/GS_IMAGE_MEMORY.md). It has no registers, no drawing and no timing: only places and values.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/texture/gs_address.h"

namespace kamata::assets::gs {

class ImageMemory {
 public:
  // A memory of `fill` bytes (zero by default). The chains write what they write; the fill is what is left unwritten, so playing the
  // same chains on two fills shows which bytes a texture really depends on (the coverage check of the course textures).
  explicit ImageMemory(std::uint8_t fill = 0) : bytes_(kMemoryBytes, fill) {}

  // The pixel at (x, y): the 32-bit word for Ct32, the index for the other modes (0 to 255 for T8 and T8H, 0 to 15 for T4, T4HH and T4HL; the two "high" modes read the top bits of the word the
// colour modes would store and leave the rest of it alone when written).
  std::uint32_t read(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y) const;
  // Stores `value` (its low 8 or 4 bits for the indexed modes) at (x, y).
  void write(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t value);

  // The bulk forms of read and write, by the tables of gs_address.h's rowPlacer: each does exactly what the same calls of read and write, in row order and left to right, would do. They are what the loader uses;
  // read and write (by pixelPlace, the plain statement of the layout) are the reference assets_gs_bulk_unit compares these with.
  // The `width` x `height` pixels from (x, y), row after row, as read gives them (the low 8 bits of each for the byte form). `out` must hold exactly width * height values (a contract: anything else aborts).
  void readRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::span<std::uint32_t> out) const;
  void readRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::span<std::uint8_t> out) const;
  // Stores `values` along the row from (x, y), as write does for each.
  void writeRow(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::span<const std::uint32_t> values);
  // Stores `value` in every pixel of the rectangle, row after row.
  void fillRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::uint32_t value);

  std::span<const std::uint8_t> bytes() const { return bytes_; }

 private:
  std::vector<std::uint8_t> bytes_;
};

}  // namespace kamata::assets::gs
