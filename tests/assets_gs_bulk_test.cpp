// The bulk operations of the loader's image memory (gs_address.h rowPlacer; gs_image_memory.h readRect, writeRow, fillRect) against the per-pixel
// pixelPlace, read and write they must equal, in all six storage modes: one whole page each, random rectangles over buffers of several widths and bases
// (crossing page borders and the end of the 4 MiB), on memories of random bytes. No byte of the game is in it.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "assets/sprite_sheet.h"
#include "assets/texture/gs_address.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/host_transfer.h"
#include "assets/texture/indexed_readback.h"
#include "assets/texture/register_texture.h"
#include "check.h"

using namespace kamata::assets;
using namespace kamata::assets::gs;

int g_failures = 0;

namespace {

constexpr std::array<PixelFormat, 6> kFormats = {PixelFormat::Ct32, PixelFormat::T8, PixelFormat::T4, PixelFormat::T8H, PixelFormat::T4HH, PixelFormat::T4HL};
constexpr std::uint32_t kBlocks = kMemoryBytes / kBlockBytes;

std::uint32_t pageWidth(PixelFormat f) { return usesWordPlaces(f) ? 64u : 128u; }
std::uint32_t pageHeight(PixelFormat f) { return usesWordPlaces(f) ? 32u : f == PixelFormat::T8 ? 64u : 128u; }
std::uint32_t valueMask(PixelFormat f) { return f == PixelFormat::Ct32 ? 0xFFFFFFFFu : isEightBit(f) ? 0xFFu : 0xFu; }

// A memory of random bytes: every word written through a Ct32 buffer 1024 pixels wide, which covers the 4 MiB.
ImageMemory randomMemory(std::mt19937& rng) {
  ImageMemory memory;
  const PixelBuffer all{0, 16, PixelFormat::Ct32};
  for (std::uint32_t y = 0; y < 1024; ++y) {
    for (std::uint32_t x = 0; x < 1024; ++x) memory.write(all, x, y, rng());
  }
  return memory;
}

bool sameBytes(const ImageMemory& a, const ImageMemory& b) { return a.bytes().size() == b.bytes().size() && std::equal(a.bytes().begin(), a.bytes().end(), b.bytes().begin()); }

// A random buffer of the mode: widths the mode allows, and a base anywhere, often within a few pages of the end of memory.
PixelBuffer randomBuffer(std::mt19937& rng, PixelFormat f) {
  PixelBuffer b;
  b.format = f;
  b.widthIn64 = usesWordPlaces(f) ? 1 + rng() % 9 : 2 * (1 + rng() % 5);
  b.basePointer = (rng() % 3 == 0) ? kBlocks - 1 - rng() % 64 : rng() % kBlocks;
  return b;
}

void testPlacesOfWholePages() {
  for (const PixelFormat f : kFormats) {
    const PixelBuffer buffer{37, 4, f};
    const std::uint32_t w = pageWidth(f), h = pageHeight(f);
    // The page, the page next to it and the first of the next row of pages.
    for (const std::uint32_t originX : {0u, w, 4 * 64u - w}) {
      for (const std::uint32_t originY : {0u, h}) {
        for (std::uint32_t y = 0; y < h; ++y) {
          const RowPlacer placer = rowPlacer(buffer, originY + y);
          for (std::uint32_t x = 0; x < w; ++x) CHECK(placer(originX + x) == pixelPlace(buffer, originX + x, originY + y));
        }
      }
    }
  }
}

void testReadWholePage() {
  std::mt19937 rng(7);
  const ImageMemory memory = randomMemory(rng);
  for (const PixelFormat f : kFormats) {
    const PixelBuffer buffer{101, 2, f};
    const std::uint32_t w = pageWidth(f), h = pageHeight(f);
    std::vector<std::uint32_t> words(std::size_t{w} * h);
    std::vector<std::uint8_t> bytes(words.size());
    memory.readRect(buffer, w, 0, w, h, words);
    memory.readRect(buffer, w, 0, w, h, bytes);
    for (std::uint32_t y = 0; y < h; ++y) {
      for (std::uint32_t x = 0; x < w; ++x) {
        const std::uint32_t expected = memory.read(buffer, w + x, y);
        CHECK(words[std::size_t{y} * w + x] == expected);
        CHECK(bytes[std::size_t{y} * w + x] == static_cast<std::uint8_t>(expected));
      }
    }
  }
}

void testWritesOfWholePage() {
  std::mt19937 rng(11);
  const ImageMemory start = randomMemory(rng);
  for (const PixelFormat f : kFormats) {
    const PixelBuffer buffer{9, 2, f};
    const std::uint32_t w = pageWidth(f), h = pageHeight(f);
    ImageMemory bulk = start, plain = start;
    std::vector<std::uint32_t> row(w);
    for (std::uint32_t y = 0; y < h; ++y) {
      for (auto& v : row) v = rng();
      bulk.writeRow(buffer, 0, y, row);
      for (std::uint32_t x = 0; x < w; ++x) plain.write(buffer, x, y, row[x]);
    }
    CHECK(sameBytes(bulk, plain));
  }
}

void testRandomRectangles() {
  std::mt19937 rng(12345);
  const ImageMemory start = randomMemory(rng);
  for (const PixelFormat f : kFormats) {
    for (int round = 0; round < 60; ++round) {
      const PixelBuffer buffer = randomBuffer(rng, f);
      const std::uint32_t x = rng() % (buffer.widthIn64 * 64 + 40), y = rng() % 150;
      const std::uint32_t width = 1 + rng() % 300, height = 1 + rng() % 40;

      std::vector<std::uint32_t> words(std::size_t{width} * height);
      std::vector<std::uint8_t> bytes(words.size());
      start.readRect(buffer, x, y, width, height, words);
      start.readRect(buffer, x, y, width, height, bytes);
      for (std::uint32_t row = 0; row < height; ++row) {
        for (std::uint32_t column = 0; column < width; ++column) {
          const std::uint32_t expected = start.read(buffer, x + column, y + row);
          CHECK(words[std::size_t{row} * width + column] == expected);
          CHECK(bytes[std::size_t{row} * width + column] == static_cast<std::uint8_t>(expected));
        }
      }

      ImageMemory bulk = start, plain = start;
      std::vector<std::uint32_t> values(width);
      for (auto& v : values) v = rng();
      bulk.writeRow(buffer, x, y, values);
      for (std::uint32_t column = 0; column < width; ++column) plain.write(buffer, x + column, y, values[column]);
      CHECK(sameBytes(bulk, plain));

      const std::uint32_t value = rng() & valueMask(f);
      bulk.fillRect(buffer, x, y, width, height, value);
      for (std::uint32_t row = 0; row < height; ++row) {
        for (std::uint32_t column = 0; column < width; ++column) plain.write(buffer, x + column, y + row, value);
      }
      CHECK(sameBytes(bulk, plain));
    }
  }
}

// Rectangles whose rows run across the end of memory, in the modes of every kind, so the wrap lands inside a row.
void testWrapAtTheEndOfMemory() {
  std::mt19937 rng(99);
  const ImageMemory start = randomMemory(rng);
  for (const PixelFormat f : kFormats) {
    for (std::uint32_t back = 0; back < 20; ++back) {
      PixelBuffer buffer;
      buffer.format = f;
      buffer.widthIn64 = 4;
      buffer.basePointer = kBlocks - 1 - back * 3;
      std::vector<std::uint8_t> bytes(std::size_t{256} * 70);
      start.readRect(buffer, 0, 0, 256, 70, bytes);
      for (std::uint32_t y = 0; y < 70; ++y) {
        for (std::uint32_t x = 0; x < 256; ++x) CHECK(bytes[std::size_t{y} * 256 + x] == static_cast<std::uint8_t>(start.read(buffer, x, y)));
      }
      ImageMemory bulk = start, plain = start;
      bulk.fillRect(buffer, 3, 5, 250, 60, 0x5Au);
      for (std::uint32_t y = 5; y < 65; ++y) {
        for (std::uint32_t x = 3; x < 253; ++x) plain.write(buffer, x, y, 0x5Au);
      }
      CHECK(sameBytes(bulk, plain));
    }
  }
}

// The host transfer's batching of pixels into row pieces against a per-pixel model of what the data means (the order of the bits in a byte, the padding of the last quadword).
std::vector<std::uint32_t> pixelsOf(PixelFormat f, const std::vector<std::uint8_t>& data, std::size_t count) {
  std::vector<std::uint32_t> pixels;
  for (std::size_t at = 0; pixels.size() < count; ++at) {
    switch (f) {
      case PixelFormat::Ct32:
        pixels.push_back(std::uint32_t{data[4 * at]} | std::uint32_t{data[4 * at + 1]} << 8 | std::uint32_t{data[4 * at + 2]} << 16 | std::uint32_t{data[4 * at + 3]} << 24);
        break;
      case PixelFormat::T8:
      case PixelFormat::T8H: pixels.push_back(data[at]); break;
      default:
        pixels.push_back(data[at] & 15u);
        if (pixels.size() < count) pixels.push_back(data[at] >> 4);
        break;
    }
  }
  return pixels;
}

struct TransferSetup {
  PixelFormat format;
  std::uint32_t widthIn64, block, x, y, width, height;
};

void startTransfer(HostTransfer& transfer, const TransferSetup& s) {
  CHECK(transfer.writeRegister(HostTransfer::kBitBltBuf, std::uint64_t{static_cast<std::uint8_t>(s.format)} << 56 | std::uint64_t{s.widthIn64} << 48 | std::uint64_t{s.block} << 32).ok());
  CHECK(transfer.writeRegister(HostTransfer::kTrxPos, std::uint64_t{s.y} << 48 | std::uint64_t{s.x} << 32).ok());
  CHECK(transfer.writeRegister(HostTransfer::kTrxReg, std::uint64_t{s.height} << 32 | s.width).ok());
  CHECK(transfer.writeRegister(HostTransfer::kTrxDir, 0).ok());
}

void testHostTransferBatching() {
  std::mt19937 rng(2024);
  const ImageMemory start = randomMemory(rng);
  const std::array<TransferSetup, 6> setups = {{
      {PixelFormat::Ct32, 6, 100, 5, 2, 300, 3},      // rows wider than a batch of 256
      {PixelFormat::T8, 6, 200, 7, 3, 300, 3},
      {PixelFormat::T8H, 6, 300, 0, 1, 257, 4},
      {PixelFormat::T4, 6, 400, 9, 0, 301, 2},        // an odd count: the last high nibble is padding
      {PixelFormat::T4HH, 6, 500, 2, 5, 256, 2},
      {PixelFormat::T4HL, 6, 16380, 1, 0, 255, 3},    // near the end of memory
  }};
  for (const TransferSetup& s : setups) {
    const std::size_t count = std::size_t{s.width} * s.height;
    const std::size_t payload = (count * bitsPerPixel(s.format) + 7) / 8;
    std::vector<std::uint8_t> data((payload + 15) / 16 * 16);
    for (auto& b : data) b = static_cast<std::uint8_t>(rng());
    const PixelBuffer buffer{s.block, s.widthIn64, s.format};

    ImageMemory expected = start;
    const std::vector<std::uint32_t> pixels = pixelsOf(s.format, data, count);
    for (std::size_t i = 0; i < count; ++i) expected.write(buffer, s.x + static_cast<std::uint32_t>(i % s.width), s.y + static_cast<std::uint32_t>(i / s.width), pixels[i]);

    // The data in pieces of whole quadwords of every size, so that pieces end in the middle of a row, and in one piece.
    for (const std::size_t quadwords : {std::size_t{1}, std::size_t{3}, std::size_t{17}, data.size() / 16}) {
      ImageMemory memory = start;
      HostTransfer transfer(memory);
      startTransfer(transfer, s);
      for (std::size_t at = 0; at < data.size(); at += quadwords * 16) {
        const std::size_t n = std::min(quadwords * 16, data.size() - at);
        CHECK(transfer.imageData(std::span<const std::uint8_t>(data.data() + at, n)).ok());
      }
      CHECK(!transfer.inProgress());
      CHECK(sameBytes(memory, expected));
    }

    // A piece that ends inside a byte-sized pixel's data but not a 32-bit pixel's: the 32-bit mode refuses it, after storing the whole pixels before it.
    if (s.format == PixelFormat::Ct32) {
      ImageMemory memory = start, model = start;
      HostTransfer transfer(memory);
      startTransfer(transfer, s);
      CHECK(!transfer.imageData(std::span<const std::uint8_t>(data.data(), 22)).ok());   // five pixels and two bytes
      for (std::size_t i = 0; i < 5; ++i) model.write(buffer, s.x + static_cast<std::uint32_t>(i), s.y, pixels[i]);
      CHECK(sameBytes(memory, model));
    }
  }
}

// Part of a register's texture against the whole texture: the same texels, cells and crops, for rectangles over the texture and cells in and outside it.
void testRegisterWindows() {
  std::mt19937 rng(77);
  const ImageMemory a = randomMemory(rng);
  for (const PixelFormat f : {PixelFormat::T8, PixelFormat::T4, PixelFormat::T8H, PixelFormat::T4HH, PixelFormat::T4HL}) {
    for (int round = 0; round < 25; ++round) {
      RegisterFields fields;
      fields.formatCode = static_cast<std::uint32_t>(f);
      fields.widthLog2 = 5 + rng() % 4;
      fields.heightLog2 = 5 + rng() % 4;
      fields.widthIn64 = usesWordPlaces(f) ? 1 + rng() % 8 : 2 * (1 + rng() % 4);
      fields.texelBlock = rng() % kBlocks;
      fields.paletteBlock = rng() % kBlocks;
      fields.paletteOffset = isEightBit(f) ? 0 : rng() % 16;
      ImageMemory b = a;
      const PixelBuffer texels{fields.texelBlock, fields.widthIn64, f};
      b.fillRect(texels, rng() % 40, rng() % 40, 1 + rng() % 60, 1 + rng() % 60, 1 + rng() % 3);   // some texels differ between the fills

      const auto whole = readRegisterTexture(a, fields, std::nullopt);
      const auto wholeOnes = readRegisterTexture(b, fields, std::nullopt);
      CHECK(whole.ok() && wholeOnes.ok());
      const std::uint32_t W = whole.value.width, H = whole.value.height;
      const TextureRect rect{static_cast<std::uint32_t>(rng() % W), static_cast<std::uint32_t>(rng() % H), 1 + static_cast<std::uint32_t>(rng() % (W + 8)), 1 + static_cast<std::uint32_t>(rng() % (H + 8))};
      const auto zeros = readRegisterTextureRect(a, fields, std::nullopt, rect);
      const auto ones = readRegisterTextureRect(b, fields, std::nullopt, rect);
      CHECK(zeros.ok() && ones.ok());
      const RegisterWindow& wz = zeros.value;
      CHECK(wz.fullWidth == W && wz.fullHeight == H && wz.u == rect.u && wz.v == rect.v);
      CHECK(wz.texture.width == std::min(rect.width, W - rect.u) && wz.texture.height == std::min(rect.height, H - rect.v));
      CHECK(wz.texture.palette == whole.value.palette && wz.texture.indexed);
      for (std::uint32_t y = 0; y < wz.texture.height; ++y) {
        for (std::uint32_t x = 0; x < wz.texture.width; ++x) CHECK(wz.texture.indices[std::size_t{y} * wz.texture.width + x] == whole.value.indices[std::size_t{rect.v + y} * W + rect.u + x]);
      }

      for (int k = 0; k < 30; ++k) {
        // A cell inside the window, and one wholly outside the texture.
        SpriteRecord cell;
        const std::uint32_t cu = wz.u + rng() % wz.texture.width, cv = wz.v + rng() % wz.texture.height;
        cell.u = static_cast<std::int16_t>(cu);
        cell.v = static_cast<std::int16_t>(cv);
        cell.width = static_cast<std::int16_t>(1 + rng() % (wz.u + wz.texture.width - cu));
        cell.height = static_cast<std::int16_t>(1 + rng() % (wz.v + wz.texture.height - cv));
        CHECK(cellWritten(wz, ones.value, cell) == cellWritten(whole.value, wholeOnes.value, cell));
        const CpuTexture cropWindow = cropTexture(wz, cell.u, cell.v, cell.width, cell.height), cropWhole = cropTexture(whole.value, cell.u, cell.v, cell.width, cell.height);
        CHECK(cropWindow.indices == cropWhole.indices && cropWindow.palette == cropWhole.palette && cropWindow.width == cropWhole.width && cropWindow.height == cropWhole.height);

        SpriteRecord outside = cell;
        outside.u = static_cast<std::int16_t>(W + 3);
        CHECK(!cellWritten(wz, ones.value, outside) && !cellWritten(whole.value, wholeOnes.value, outside));
        const CpuTexture blankWindow = cropTexture(wz, outside.u, cell.v, 4, 4), blankWhole = cropTexture(whole.value, outside.u, cell.v, 4, 4);
        CHECK(blankWindow.indices == blankWhole.indices);
      }
    }
  }
}

void testRegisterRects() {
  RegisterRects rects;
  rects.include(7, 10, 20, 5, 5);
  rects.include(7, 30, 4, 2, 2);
  rects.include(7, -6, 50, 10, 1);   // cut at the corner: columns 0 to 4
  rects.include(9, 3, 3, 0, 4);      // empty: named all the same
  const TextureRect seven = rects.of(7), nine = rects.of(9);
  CHECK(seven.u == 0 && seven.v == 4 && seven.width == 32 && seven.height == 47);
  CHECK(nine.width == 0 && nine.height == 0);
}

// A broken precondition aborts the program in every build: each case runs in a process of its own and must not exit normally.
int contractCase(int which) {
  std::mt19937 rng(5);
  ImageMemory memory;
  const PixelBuffer buffer{0, 2, PixelFormat::T8};
  RegisterFields fields;
  fields.formatCode = static_cast<std::uint32_t>(PixelFormat::T8);
  fields.widthLog2 = 6;
  fields.heightLog2 = 6;
  fields.widthIn64 = 2;
  const auto window = readRegisterTextureRect(memory, fields, std::nullopt, TextureRect{8, 8, 8, 8});
  SpriteRecord cell;
  cell.u = 40;
  cell.v = 40;
  cell.width = 2;
  cell.height = 2;
  switch (which) {
    case 0: {
      std::vector<std::uint8_t> small(10);
      memory.readRect(buffer, 0, 0, 4, 4, small);
      break;
    }
    case 1: cellWritten(window.value, window.value, cell); break;
    case 2: cropTexture(window.value, 40, 40, 2, 2); break;
    case 3: RegisterRects().of(1); break;
    case 4: readPalette(memory, 0, 250, 10); break;
  }
  return 0;
}

void testContractViolationsAbort(const char* self) {
  for (int which = 0; which < 5; ++which) {
    const std::string command = std::string("\"\"") + self + "\" --contract " + std::to_string(which) + " >nul 2>nul\"";
    CHECK(std::system(command.c_str()) != 0);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--contract") return contractCase(std::atoi(argv[2]));
  testPlacesOfWholePages();
  testReadWholePage();
  testWritesOfWholePage();
  testRandomRectangles();
  testWrapAtTheEndOfMemory();
  testHostTransferBatching();
  testRegisterWindows();
  testRegisterRects();
  testContractViolationsAbort(argv[0]);
  if (g_failures == 0) std::printf("assets gs bulk tests OK\n");
  return g_failures == 0 ? 0 : 1;
}
