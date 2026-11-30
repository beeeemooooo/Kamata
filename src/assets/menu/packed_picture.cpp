#include "assets/menu/packed_picture.h"

#include <algorithm>
#include <string>

#include "assets/picture_run.h"
#include "assets/texture/course_chain.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kLimit = std::size_t{16} << 20;   // no picture of the pack is a tenth of it

// Paints `source` (RGBA) over `sheet` at (x, y).
void paint(RgbaSheet& sheet, const RgbaSheet& source, std::uint32_t x, std::uint32_t y) {
  for (std::uint32_t row = 0; row < source.height; ++row) {
    std::copy_n(source.rgba.begin() + std::size_t{row} * source.width * 4, std::size_t{source.width} * 4, sheet.rgba.begin() + (std::size_t{y + row} * sheet.width + x) * 4);
  }
}

}  // namespace

core::Outcome<PackedPicture> readPackedPicture(std::span<const std::uint8_t> section, const std::string& subject) {
  auto chain = expandPackedStream(section, kLimit);
  if (!chain.ok()) return core::Outcome<PackedPicture>::failure(subject + ": " + chain.error);
  return readChainPicture(chain.value, subject);
}

core::Outcome<PackedPicture> readChainPicture(std::span<const std::uint8_t> chain, const std::string& subject) {
  using Result = core::Outcome<PackedPicture>;
  auto stream = extractChainGifStream(chain, DirectCodes::Either);
  if (!stream.ok()) return Result::failure(subject + ": " + stream.error);
  auto run = readPictureStream(stream.value, subject);
  if (!run.ok()) return Result::failure(run.error);
  PackedPicture picture;
  for (const RunPicture& cell : run.value.pictures) {
    picture.sheet.width = std::max(picture.sheet.width, cell.x + cell.texture.width);
    picture.sheet.height = std::max(picture.sheet.height, cell.y + cell.texture.height);
  }
  picture.sheet.rgba.assign(std::size_t{picture.sheet.width} * picture.sheet.height * 4, 0);
  for (const RunPicture& cell : run.value.pictures) {
    paint(picture.sheet, sheetOfTexture(cell.texture), cell.x, cell.y);
    picture.cells.push_back({cell.paletteBlock, cell.x, cell.y, cell.texture.width, cell.texture.height, cell.block});
  }
  return Result::success(std::move(picture));
}

core::Outcome<std::vector<PackedCellSheet>> readChainCells(std::span<const std::uint8_t> chain, const std::string& subject) {
  using Result = core::Outcome<std::vector<PackedCellSheet>>;
  auto stream = extractChainGifStream(chain, DirectCodes::Either);
  if (!stream.ok()) return Result::failure(subject + ": " + stream.error);
  auto run = readPictureStream(stream.value, subject);
  if (!run.ok()) return Result::failure(run.error);
  std::vector<PackedCellSheet> cells;
  for (const RunPicture& cell : run.value.pictures)
    cells.push_back({{cell.paletteBlock, cell.x, cell.y, cell.texture.width, cell.texture.height, cell.block}, sheetOfTexture(cell.texture)});
  return Result::success(std::move(cells));
}

core::Outcome<std::vector<std::uint8_t>> expandPackedStream(std::span<const std::uint8_t> packed, std::size_t limit) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  if (packed.size() < 2) return Result::failure("the packed stream is shorter than its two header bytes");
  const std::uint32_t distanceBits = packed[0];
  if (distanceBits < 1 || distanceBits > 15) return Result::failure("the packed stream's distance bits are " + std::to_string(distanceBits));
  std::size_t at = 2;
  std::uint32_t flags = packed[1];
  std::vector<std::uint8_t> out;
  const auto next = [&](std::uint32_t& value) {
    if (at >= packed.size()) return false;
    value = packed[at++];
    return true;
  };
  while (flags != 0) {
    std::uint32_t rest = flags >> 1, current = flags;
    while (rest != 0) {
      if ((current & 1) != 0) {
        std::uint32_t literal = 0;
        if (!next(literal)) return Result::failure("the packed stream ends inside a group");
        out.push_back(static_cast<std::uint8_t>(literal));
      } else {
        std::uint32_t high = 0, low = 0;
        if (!next(high) || !next(low)) return Result::failure("the packed stream ends inside a match");
        const std::uint32_t word = high << 8 | low;
        std::uint32_t distance = word & ((1u << distanceBits) - 1u), length = word >> distanceBits;
        if (distance == 0) distance = 1u << distanceBits;
        if (length == 0) length = 1u << (16 - distanceBits);
        if (distance > out.size()) return Result::failure("a match reaches before the start of the output");
        if (out.size() + length > limit) return Result::failure("the expanded picture is over " + std::to_string(limit) + " bytes");
        for (std::uint32_t i = 0; i < length; ++i) out.push_back(out[out.size() - distance]);
      }
      current = rest;
      rest >>= 1;
    }
    if (!next(flags)) return Result::failure("the packed stream ends before its last flag byte");
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
