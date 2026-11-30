#include "assets/menu/ending_cards.h"

#include <algorithm>

#include "assets/code_constants.h"

namespace kamata::assets {

namespace {

constexpr std::uint32_t kCardRecordBytes = 0x28, kStripBytes = 0x20, kCrewPieceBytes = 0x14;
constexpr std::uint8_t kTileInterior = 0xC0, kTileLine = 0x60;   // the chip's alpha bytes (0x80 is 1)

std::uint64_t readU64(ImageReader& read, std::uint32_t address) { return read.u32(address) | static_cast<std::uint64_t>(read.u32(address + 4)) << 32; }
std::int16_t readS16(ImageReader& read, std::uint32_t address) { return static_cast<std::int16_t>(read.u16(address)); }

}  // namespace

core::Outcome<EndingCardTables> readEndingCardTables(const ExecutableImage& image, const EndingRelease& release) {
  using Result = core::Outcome<EndingCardTables>;
  ImageReader read(image);
  EndingCardTables out;
  for (std::size_t i = 0; i < out.records.size(); ++i) {
    const std::uint32_t at = release.cardTable + static_cast<std::uint32_t>(i) * kCardRecordBytes;
    EndingCardRecord& r = out.records[i];
    r.texture = readU64(read, at + 8);
    r.uvFirst = read.u32(at + 0x10);
    r.uvSecond = read.u32(at + 0x14);
    r.x = readS16(read, at + 0x18), r.y = readS16(read, at + 0x1A);
    r.dx = readS16(read, at + 0x1C), r.dy = readS16(read, at + 0x1E);
    r.width = readS16(read, at + 0x20), r.height = readS16(read, at + 0x22);
    r.dwidth = readS16(read, at + 0x24), r.dheight = readS16(read, at + 0x26);
  }
  for (std::size_t i = 0; i < out.strips.size(); ++i) {
    const std::uint32_t at = release.cardStrips + static_cast<std::uint32_t>(i) * kStripBytes;
    EndingStrip& s = out.strips[i];
    s.texture = readU64(read, at);
    s.uvFirst = read.u32(at + 8);
    s.uvSecond = read.u32(at + 0xC);
    s.width = read.s32(at + 0x10), s.height = read.s32(at + 0x14);
    s.pivotX = read.s32(at + 0x18), s.pivotY = read.s32(at + 0x1C);
  }
  for (std::size_t i = 0; i < out.crew.size(); ++i) {
    const std::uint32_t at = release.crewPieces + static_cast<std::uint32_t>(i) * kCrewPieceBytes;
    EndingCrewPiece& c = out.crew[i];
    c.uvFirst = read.u32(at);
    c.uvSecond = read.u32(at + 4);
    c.x = readS16(read, at + 8), c.y = readS16(read, at + 10);
    c.dx = readS16(read, at + 12), c.dy = readS16(read, at + 14);
    c.width = readS16(read, at + 16), c.height = readS16(read, at + 18);
  }
  CodeConstants constants(read);
  out.crewTexture = constants.readWide(release.crewTexture);
  out.tickerTexture = constants.readWide(release.tickerTexture);
  if (const core::Status ok = read.status(); !ok.ok()) return Result::failure("the ending's title cards: " + ok.error);
  if (!constants.error().empty()) return Result::failure("the ending's texture words: " + constants.error());
  return Result::success(std::move(out));
}

RgbaSheet endingGlowSheet() {
  RgbaSheet sheet;
  sheet.width = kEndingGlowTile * kEndingGlowTilesWide;
  sheet.height = kEndingGlowTile * kEndingGlowTilesHigh;
  sheet.rgba.assign(std::size_t{sheet.width} * sheet.height * 4, 0);
  for (std::uint32_t y = 0; y < sheet.height; ++y) {
    for (std::uint32_t x = 0; x < sheet.width; ++x) {
      const std::uint32_t tx = x % kEndingGlowTile, ty = y % kEndingGlowTile;
      const std::uint32_t chipAlpha = (tx % 4 == 0 || ty % 4 == 0) ? kTileLine : kTileInterior;
      sheet.rgba[(std::size_t{y} * sheet.width + x) * 4 + 3] = static_cast<std::uint8_t>((chipAlpha * 255 + 128) / 256);   // the chip's alpha over 256, as a factor of two
    }
  }
  return sheet;
}

}  // namespace kamata::assets
