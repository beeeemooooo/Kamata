#pragma once
// Where a pixel lives in the local memory of the PS2's graphics chip, for the three pixel storage modes the car texture chains use
// (docs/formats/GS_IMAGE_MEMORY.md, 2). Pure arithmetic: a memory of 4 MiB is cut into pages of 8 KiB, a page into 32 blocks of 256
// bytes, a block into four columns of 64 bytes; each mode has its own pixel order inside them. Read at load and never kept: nothing
// of the chip's memory exists once the textures are decoded.
#include <cstdint>
#include <optional>

namespace kamata::assets::gs {

constexpr std::uint32_t kMemoryBytes = 4u * 1024u * 1024u;
constexpr std::uint32_t kBlockBytes = 256;  // the unit of every base pointer
constexpr std::uint32_t kPageBytes = 8192;

// The pixel storage modes, numbered as the chip's registers number them (PSM).
enum class PixelFormat : std::uint8_t {
  Ct32 = 0,   // 32-bit colour, four bytes a pixel
  T8 = 19,    // 8-bit indices, one byte a pixel
  T4 = 20,    // 4-bit indices, two pixels a byte (the first in the low half)
  // The two modes that keep an index in the top bits of a 32-bit word laid out as Ct32 (the rest of the word is another picture's): the eight bits 24 to 31, the four bits 28 to 31 and the four bits 24 to 27.
  T8H = 27,
  T4HH = 44,
  T4HL = 36,  // the four bits 24 to 27 of such a word
};

// Whether the mode's pixels lie where Ct32's do (a 32-bit word each, whatever part of it the mode reads).
constexpr bool usesWordPlaces(PixelFormat format) { return format == PixelFormat::Ct32 || format == PixelFormat::T8H || format == PixelFormat::T4HH || format == PixelFormat::T4HL; }

// The mode a PSM code names, when it is one of those above.
std::optional<PixelFormat> formatFromCode(std::uint32_t code);

// Whether the mode's index is eight bits (a palette of 256) rather than four (16).
constexpr bool isEightBit(PixelFormat format) { return format == PixelFormat::T8 || format == PixelFormat::T8H; }

// The width of a pixel in a host transfer's data (the T8H and T4 "high" modes send an index only, though they are stored in 32-bit words: see usesWordPlaces).
constexpr std::uint32_t bitsPerPixel(PixelFormat format) {
  return format == PixelFormat::Ct32 ? 32u : isEightBit(format) ? 8u : 4u;
}

// A rectangular image laid out in memory: where it starts, how wide a row of pages is, and the mode.
struct PixelBuffer {
  std::uint32_t basePointer = 0;  // in blocks of 256 bytes
  std::uint32_t widthIn64 = 0;    // in units of 64 pixels; the modes with pages of 128 pixels need an even number
  PixelFormat format = PixelFormat::Ct32;
};

// The place of pixel (x, y), counted in pixels of the buffer's own mode from the start of memory: a 32-bit word index for Ct32 (and for T8H and T4HH, which keep
// their index in part of that word), a byte index for T8, a nibble index for T4. Addresses past the end of memory wrap, as the chip's address bus does.
std::uint32_t pixelPlace(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y);

// The places of the pixels of one row, by tables: inside a page the place is the sum of a part that depends on the column and a part that depends on the row (for the indexed modes the column
// part has two forms, chosen by a parity of the row). `rowPlacer(buffer, y)(x)` is exactly `pixelPlace(buffer, x, y)`; `pixelPlace` stays the plain statement of the layout and the reference this
// is tested against. A RowPlacer is cheap to call and meant to be inlined into the loop over x.
class RowPlacer {
 public:
  std::uint32_t operator()(std::uint32_t x) const { return (rowBase_ + (x >> pageShift_) * pageStride_ + column_[x & columnMask_]) & memoryMask_; }

 private:
  friend RowPlacer rowPlacer(const PixelBuffer& buffer, std::uint32_t y);

  const std::uint32_t* column_ = nullptr;  // the column's part of the place inside a page, by x modulo the page's width
  std::uint32_t rowBase_ = 0;              // the buffer's base, the row of pages and the row's part
  std::uint32_t columnMask_ = 0;
  std::uint32_t pageShift_ = 0;            // log2 of the page's width
  std::uint32_t pageStride_ = 0;           // places from one page to the next in a row of pages
  std::uint32_t memoryMask_ = 0;           // the memory's size in places, less one: addresses past the end wrap
};
RowPlacer rowPlacer(const PixelBuffer& buffer, std::uint32_t y);

}  // namespace kamata::assets::gs
