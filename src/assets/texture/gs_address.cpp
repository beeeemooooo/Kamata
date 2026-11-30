#include "assets/texture/gs_address.h"

#include <array>

namespace kamata::assets::gs {

namespace {

constexpr std::uint32_t kMemoryUnits32 = kMemoryBytes / 4;

// The number of a block inside its page, from the block's column and row in the page. Pages hold 32 blocks, and the numbers run in
// Z-order pairs: one bit of the column, one of the row, alternately, the last column bits on top.
constexpr std::uint32_t blockNumberWide(std::uint32_t blockX, std::uint32_t blockY) {  // 8 blocks across, 4 down (Ct32, T8)
  return (blockX & 1) | ((blockY & 1) << 1) | (((blockX >> 1) & 1) << 2) | (((blockY >> 1) & 1) << 3) | ((blockX >> 2) << 4);
}
constexpr std::uint32_t blockNumberTall(std::uint32_t blockX, std::uint32_t blockY) {  // 4 blocks across, 8 down (T4)
  return (blockY & 1) | ((blockX & 1) << 1) | (((blockY >> 1) & 1) << 2) | ((blockX >> 1) << 3) | ((blockY >> 2) << 4);
}

// The word of a 64-byte column that holds the pixel at (x mod 8, row) of a pair of rows: the 32-bit order inside a column.
constexpr std::uint32_t columnWord(std::uint32_t x, std::uint32_t row) { return (x & 1) | (row << 1) | (((x >> 1) & 3) << 2); }

// The pixel order inside a column of the 8-bit and 4-bit modes: four rows, the two pairs of rows interleaved byte by byte (or
// nibble by nibble) in the words of one 32-bit column: the first pair of rows takes the first lane of each group of pixels, the
// second pair the next lane. The halves of a row (pixels 0 to 3 and 4 to 7 of every eight) trade places in the second pair of an
// even column and in the first pair of an odd one.
struct IndexedSlot {
  std::uint32_t word;  // the word of the 64-byte column
  std::uint32_t lane;  // 0 or 1: which pair of rows, and so which byte (T8) or nibble (T4) of the pixel's group
};
constexpr IndexedSlot indexedSlot(std::uint32_t x, std::uint32_t rowInColumn, std::uint32_t column) {
  const std::uint32_t lane = rowInColumn >> 1;
  const std::uint32_t xInHalf = (x & 7) ^ (((lane ^ column) & 1) ? 4u : 0u);
  return {columnWord(xInHalf, rowInColumn & 1), lane};
}

// The tables of rowPlaces, built from the functions above. A place inside a page is the sum of a part of the column and a part of the row because the block number, the column number and the pixel
// order of a column are made of separate bits of x and of y. The indexed modes swap the halves of a row by a parity of the row (indexedSlot), so their column part comes in two forms.
constexpr std::uint32_t kWordPageWidth = 64, kWordPageHeight = 32;        // Ct32 and the "high" modes
constexpr std::uint32_t kBytePageWidth = 128, kBytePageHeight = 64;       // T8
constexpr std::uint32_t kNibblePageWidth = 128, kNibblePageHeight = 128;  // T4

// The parity that indexedSlot XORs into the half swap: the lane (bit 1 of the row) against the column's low bit (bit 2 of the row).
constexpr std::uint32_t swapParity(std::uint32_t y) { return ((y >> 1) ^ (y >> 2)) & 1u; }

struct WordTables {
  std::array<std::uint32_t, kWordPageWidth> x{};
  std::array<std::uint32_t, kWordPageHeight> y{};
};
constexpr WordTables makeWordTables() {
  WordTables t;
  for (std::uint32_t x = 0; x < kWordPageWidth; ++x) t.x[x] = blockNumberWide((x >> 3) & 7, 0) * 64 + columnWord(x, 0);
  for (std::uint32_t y = 0; y < kWordPageHeight; ++y) t.y[y] = blockNumberWide(0, (y >> 3) & 3) * 64 + ((y >> 1) & 3) * 16 + columnWord(0, y & 1);
  return t;
}

template <std::uint32_t PageWidth, std::uint32_t PageHeight>
struct IndexedTables {
  std::array<std::array<std::uint32_t, PageWidth>, 2> x{};  // by swapParity of the row
  std::array<std::uint32_t, PageHeight> y{};
};
constexpr IndexedTables<kBytePageWidth, kBytePageHeight> makeByteTables() {
  IndexedTables<kBytePageWidth, kBytePageHeight> t;
  constexpr std::uint32_t block = kBlockBytes;
  for (std::uint32_t parity = 0; parity < 2; ++parity) {
    for (std::uint32_t x = 0; x < kBytePageWidth; ++x) {
      const std::uint32_t xInHalf = (x & 7) ^ (parity ? 4u : 0u);
      t.x[parity][x] = blockNumberWide((x >> 4) & 7, 0) * block + columnWord(xInHalf, 0) * 4 + ((x >> 3) & 1) * 2;
    }
  }
  for (std::uint32_t y = 0; y < kBytePageHeight; ++y) t.y[y] = blockNumberWide(0, (y >> 4) & 3) * block + ((y >> 2) & 3) * 64 + columnWord(0, y & 1) * 4 + ((y & 3) >> 1);
  return t;
}
constexpr IndexedTables<kNibblePageWidth, kNibblePageHeight> makeNibbleTables() {
  IndexedTables<kNibblePageWidth, kNibblePageHeight> t;
  constexpr std::uint32_t block = kBlockBytes * 2;
  for (std::uint32_t parity = 0; parity < 2; ++parity) {
    for (std::uint32_t x = 0; x < kNibblePageWidth; ++x) {
      const std::uint32_t xInHalf = (x & 7) ^ (parity ? 4u : 0u);
      t.x[parity][x] = blockNumberTall((x >> 5) & 3, 0) * block + columnWord(xInHalf, 0) * 8 + ((x >> 3) & 3) * 2;
    }
  }
  for (std::uint32_t y = 0; y < kNibblePageHeight; ++y) t.y[y] = blockNumberTall(0, (y >> 4) & 7) * block + ((y >> 2) & 3) * 128 + columnWord(0, y & 1) * 8 + ((y & 3) >> 1);
  return t;
}

constexpr WordTables kWordTables = makeWordTables();
constexpr IndexedTables<kBytePageWidth, kBytePageHeight> kByteTables = makeByteTables();
constexpr IndexedTables<kNibblePageWidth, kNibblePageHeight> kNibbleTables = makeNibbleTables();

}  // namespace

std::optional<PixelFormat> formatFromCode(std::uint32_t code) {
  switch (code) {
    case static_cast<std::uint32_t>(PixelFormat::Ct32): return PixelFormat::Ct32;
    case static_cast<std::uint32_t>(PixelFormat::T8): return PixelFormat::T8;
    case static_cast<std::uint32_t>(PixelFormat::T4): return PixelFormat::T4;
    case static_cast<std::uint32_t>(PixelFormat::T8H): return PixelFormat::T8H;
    case static_cast<std::uint32_t>(PixelFormat::T4HH): return PixelFormat::T4HH;
    case static_cast<std::uint32_t>(PixelFormat::T4HL): return PixelFormat::T4HL;
    default: return std::nullopt;
  }
}

std::uint32_t pixelPlace(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y) {
  switch (buffer.format) {
    case PixelFormat::Ct32:
    case PixelFormat::T8H:
    case PixelFormat::T4HH:
    case PixelFormat::T4HL: {  // pages of 64 x 32 pixels, blocks of 8 x 8, columns of 8 x 2
      const std::uint32_t page = (y >> 5) * buffer.widthIn64 + (x >> 6);
      const std::uint32_t block = blockNumberWide((x >> 3) & 7, (y >> 3) & 3);
      const std::uint32_t column = (y >> 1) & 3;
      const std::uint32_t word = column * 16 + columnWord(x, y & 1);
      return (buffer.basePointer * 64 + page * 2048 + block * 64 + word) % kMemoryUnits32;
    }
    case PixelFormat::T8: {  // pages of 128 x 64 pixels, blocks of 16 x 16, columns of 16 x 4
      const std::uint32_t page = (y >> 6) * (buffer.widthIn64 >> 1) + (x >> 7);
      const std::uint32_t block = blockNumberWide((x >> 4) & 7, (y >> 4) & 3);
      const std::uint32_t column = (y >> 2) & 3;
      const IndexedSlot slot = indexedSlot(x, y & 3, column);
      const std::uint32_t byteInBlock = column * 64 + slot.word * 4 + ((x >> 3) & 1) * 2 + slot.lane;
      return (buffer.basePointer * kBlockBytes + page * kPageBytes + block * kBlockBytes + byteInBlock) % kMemoryBytes;
    }
    case PixelFormat::T4: {  // pages of 128 x 128 pixels, blocks of 32 x 16, columns of 32 x 4
      const std::uint32_t page = (y >> 7) * (buffer.widthIn64 >> 1) + (x >> 7);
      const std::uint32_t block = blockNumberTall((x >> 5) & 3, (y >> 4) & 7);
      const std::uint32_t column = (y >> 2) & 3;
      const IndexedSlot slot = indexedSlot(x, y & 3, column);
      const std::uint32_t nibbleInBlock = column * 128 + slot.word * 8 + ((x >> 3) & 3) * 2 + slot.lane;
      return (buffer.basePointer * kBlockBytes * 2 + page * kPageBytes * 2 + block * kBlockBytes * 2 + nibbleInBlock) % (kMemoryBytes * 2);
    }
  }
  return 0;
}

RowPlacer rowPlacer(const PixelBuffer& buffer, std::uint32_t y) {
  RowPlacer placer;
  switch (buffer.format) {
    case PixelFormat::Ct32:
    case PixelFormat::T8H:
    case PixelFormat::T4HH:
    case PixelFormat::T4HL:
      placer.column_ = kWordTables.x.data();
      placer.rowBase_ = buffer.basePointer * 64 + (y >> 5) * buffer.widthIn64 * 2048 + kWordTables.y[y & 31];
      placer.columnMask_ = kWordPageWidth - 1;
      placer.pageShift_ = 6;
      placer.pageStride_ = 2048;
      placer.memoryMask_ = kMemoryUnits32 - 1;
      return placer;
    case PixelFormat::T8:
      placer.column_ = kByteTables.x[swapParity(y)].data();
      placer.rowBase_ = buffer.basePointer * kBlockBytes + (y >> 6) * (buffer.widthIn64 >> 1) * kPageBytes + kByteTables.y[y & 63];
      placer.columnMask_ = kBytePageWidth - 1;
      placer.pageShift_ = 7;
      placer.pageStride_ = kPageBytes;
      placer.memoryMask_ = kMemoryBytes - 1;
      return placer;
    case PixelFormat::T4:
      placer.column_ = kNibbleTables.x[swapParity(y)].data();
      placer.rowBase_ = buffer.basePointer * kBlockBytes * 2 + (y >> 7) * (buffer.widthIn64 >> 1) * kPageBytes * 2 + kNibbleTables.y[y & 127];
      placer.columnMask_ = kNibblePageWidth - 1;
      placer.pageShift_ = 7;
      placer.pageStride_ = kPageBytes * 2;
      placer.memoryMask_ = kMemoryBytes * 2 - 1;
      return placer;
  }
  return placer;
}

}  // namespace kamata::assets::gs
