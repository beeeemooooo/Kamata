// The ending's picture readers over made-up data (src/assets/menu/packed_picture.h, ending_pictures.h; docs/status/k8/ending.md 4 and 5b): a chain read without the expansion (the ending's textures are sent
// as they are), the same chain packed and read through the expansion, the rectangles of a chain each on a sheet of its own (the 8-bit pictures and the 4-bit strips of the cards' texture overlap on its one
// sheet), and a font's grid cut out of a texture. No byte of the game is in it; the match against the disc is host_game_ending.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/hud/hud_font.h"
#include "assets/menu/ending_cards.h"
#include "assets/menu/ending_textures.h"
#include "assets/menu/packed_picture.h"
#include "check.h"
#include "load_test_support.h"
#include "packed_picture_builder.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::assets::test;

int g_failures = 0;

namespace {

// Two pictures of the 4-bit mode: A (32 by 16) at block 0x2000 with the palette at 0x3800 whose colours start at 0x10, and B (16 by 8) at block 0x2400 with the palette at 0x3801 from 0x40; both lie at the corner of
// their buffers, so B overlaps A's corner on a sheet that holds both. A's texel (0, 0) is index 0, B's is index 5.
std::vector<std::uint8_t> chain() {
  GifBuilder gif;
  gif.upload(0x2000, 2, 20, 32, 16, texelImage(32, 16, [](std::uint32_t x, std::uint32_t y) { return (x + 2 * y) & 15; }));
  gif.upload(0x3800, 1, 0, 8, 2, paletteImage(0x10));
  gif.upload(0x2400, 2, 20, 16, 8, texelImage(16, 8, [](std::uint32_t x, std::uint32_t y) { return (3 * x + y + 5) & 15; }));
  gif.upload(0x3801, 1, 0, 8, 2, paletteImage(0x40));
  return dmaChain(gif.bytes);
}

std::uint8_t red(const RgbaSheet& sheet, std::uint32_t x, std::uint32_t y) { return sheet.rgba[(std::size_t{y} * sheet.width + x) * 4]; }

void testChainReaders() {
  const std::vector<std::uint8_t> bytes = chain();

  // Read as it is (the ending's textures are sent whole by the game): two cells in the order of the transfers, the sheet as wide and high as the two together.
  const auto picture = readChainPicture(bytes, "made up");
  CHECK(picture.ok());
  if (!picture.ok()) return;
  CHECK(picture.value.cells.size() == 2);
  if (picture.value.cells.size() == 2) {
    const PackedCell &a = picture.value.cells[0], &b = picture.value.cells[1];
    CHECK(a.block == 0x2000 && a.paletteBlock == 0x3800 && a.x == 0 && a.y == 0 && a.width == 32 && a.height == 16);
    CHECK(b.block == 0x2400 && b.paletteBlock == 0x3801 && b.x == 0 && b.y == 0 && b.width == 16 && b.height == 8);
  }
  CHECK(picture.value.sheet.width == 32 && picture.value.sheet.height == 16);
  CHECK(red(picture.value.sheet, 0, 0) == 0x45);    // B's corner, painted over A's (index 5 of the palette from 0x40)
  CHECK(red(picture.value.sheet, 20, 0) == 0x10 + ((20 + 0) & 15));   // outside B: A's own

  // The same bytes packed and read through the expansion: the same sheet and cells.
  const auto packed = readPackedPicture(packedLiterals(bytes), "made up, packed");
  CHECK(packed.ok());
  if (packed.ok()) {
    CHECK(packed.value.sheet.width == picture.value.sheet.width && packed.value.sheet.height == picture.value.sheet.height && packed.value.sheet.rgba == picture.value.sheet.rgba);
    CHECK(packed.value.cells.size() == picture.value.cells.size());
  }

  // The rectangles each on their own sheet: A keeps its own pixel where B overwrote it on the picture's one.
  const auto cells = readChainCells(bytes, "made up");
  CHECK(cells.ok() && cells.value.size() == 2);
  if (cells.ok() && cells.value.size() == 2) {
    CHECK(cells.value[0].sheet.width == 32 && cells.value[0].sheet.height == 16 && red(cells.value[0].sheet, 0, 0) == 0x10);
    CHECK(cells.value[1].sheet.width == 16 && cells.value[1].sheet.height == 8 && red(cells.value[1].sheet, 0, 0) == 0x45);
    CHECK(cells.value[0].cell.block == 0x2000 && cells.value[1].cell.paletteBlock == 0x3801);
  }

  // What is refused: a chain with no transfer, one cut short.
  CHECK(!readChainPicture(dmaChain({}), "empty").ok());
  CHECK(!readChainCells(dmaChain({}), "empty").ok());
  std::vector<std::uint8_t> cut = bytes;
  cut.resize(cut.size() - 16);
  CHECK(!readChainPicture(cut, "cut").ok() && !readChainCells(cut, "cut").ok());
}

void testFontCut() {
  // A texture of one cell (block 6784, palette 7, at (0, 8), 64 by 32) on a sheet of 64 by 48 whose pixel (x, y) has the red value x + y.
  PackedPicture texture;
  texture.sheet.width = 64;
  texture.sheet.height = 48;
  texture.sheet.rgba.assign(std::size_t{64} * 48 * 4, 0);
  for (std::uint32_t y = 0; y < 48; ++y)
    for (std::uint32_t x = 0; x < 64; ++x) texture.sheet.rgba[(std::size_t{y} * 64 + x) * 4] = static_cast<std::uint8_t>(x + y);
  texture.cells.push_back({7, 0, 8, 64, 32, 6784});

  HudFont font;
  font.id = 18;
  font.texture = 6784u | std::uint64_t{7} << 37;   // the base block and the palette block of the texture word
  font.u = 0;
  font.v = 8;
  font.cellWidth = 8;
  font.cellHeight = 2;
  font.cellsPerRow = 8;   // 0x60 characters in 12 rows of 2: 64 by 24

  const auto cut = endingFontSheet(texture, font);
  CHECK(cut.ok());
  if (cut.ok()) {
    CHECK(cut.value.width == 64 && cut.value.height == 24 && cut.value.rgba.size() == std::size_t{64} * 24 * 4);
    CHECK(red(cut.value, 0, 0) == 8 && red(cut.value, 5, 3) == 5 + 8 + 3 && red(cut.value, 63, 23) == 63 + 8 + 23);   // the sheet's rows from 8 on
  }

  HudFont shifted = font;   // a grid that starts further in: the same cut from its corner
  shifted.u = 4;
  shifted.cellsPerRow = 7;   // 0x60 characters in 14 rows of 2: 56 by 28, from (4, 8): to column 60 and row 36
  const auto inner = endingFontSheet(texture, shifted);
  CHECK(inner.ok() && inner.value.width == 56 && inner.value.height == 28 && red(inner.value, 0, 0) == 4 + 8);

  HudFont otherPalette = font;
  otherPalette.texture = 6784u | std::uint64_t{8} << 37;
  CHECK(!endingFontSheet(texture, otherPalette).ok());   // no cell of that palette
  HudFont otherBlock = font;
  otherBlock.texture = 6785u | std::uint64_t{7} << 37;
  CHECK(!endingFontSheet(texture, otherBlock).ok());     // nor of that block
  HudFont past = font;
  past.v = 20;   // 24 rows from 20 pass the cell's last row (40)
  CHECK(!endingFontSheet(texture, past).ok());
  HudFont noGrid = font;
  noGrid.cellsPerRow = 0;
  CHECK(!endingFontSheet(texture, noGrid).ok());
}

void testCardTables() {
  // A made-up image: 16 card records at 0x1000 (record i: start i, length 100 + i, texture word 0x1000 + i, corners, eight halfwords 10 * i + k), two strips at 0x1400 and three crew pieces at 0x1500.
  constexpr std::uint32_t kBase = 0x1000;
  std::vector<std::uint8_t> bytes(0x700, 0);
  const auto at = [&](std::uint32_t address) { return address - kBase; };
  for (std::uint32_t i = 0; i < 16; ++i) {
    const std::uint32_t r = 0x1000 + i * 0x28;
    load_test::put(bytes, at(r + 8), 0x1000 + i, 8);
    load_test::put(bytes, at(r + 0x10), 0x00080008 + i, 4);
    load_test::put(bytes, at(r + 0x14), 0x04080808 + i, 4);
    for (std::uint32_t k = 0; k < 8; ++k) load_test::put(bytes, at(r + 0x18 + 2 * k), (10 * i + k) & 0xFFFF, 2);
  }
  load_test::put(bytes, at(0x1400 + 0x00), 0x2003740529425B00ull, 8);
  load_test::put(bytes, at(0x1400 + 0x08), 0x03280008, 4);
  load_test::put(bytes, at(0x1400 + 0x0C), 0x06080338, 4);
  load_test::put(bytes, at(0x1400 + 0x10), 0x330, 4);
  load_test::put(bytes, at(0x1400 + 0x14), 0x170, 4);
  load_test::put(bytes, at(0x1400 + 0x18), 0x8D0, 4);
  load_test::put(bytes, at(0x1400 + 0x1C), static_cast<std::uint32_t>(-0x40), 4);
  for (std::uint32_t i = 0; i < 3; ++i) {
    const std::uint32_t p = 0x1500 + i * 0x14;
    load_test::put(bytes, at(p), 0x100 + i, 4);
    load_test::put(bytes, at(p + 4), 0x200 + i, 4);
    for (std::uint32_t k = 0; k < 6; ++k) load_test::put(bytes, at(p + 8 + 2 * k), (i == 1 && k == 3) ? 0xFF20 : 50 * i + k, 2);   // a negative drift
  }
  // The two texture words as the code builds them 16 bits at a time (`lui`, `ori`, `dsll 16`, `ori`, `dsll 16`, `ori`): the crew's on register 5 at 0x1580, the ticker's on register 9 at 0x15A0.
  const auto wideConstant = [&](std::uint32_t address, std::uint32_t reg, std::uint64_t value) {
    const std::uint32_t ori = 0x0D << 26 | reg << 21 | reg << 16, dsll = reg << 16 | reg << 11 | 16 << 6 | 0x38;
    const std::uint32_t words[6] = {0x0Fu << 26 | reg << 16 | static_cast<std::uint32_t>(value >> 48), ori | static_cast<std::uint32_t>(value >> 32 & 0xFFFF), dsll,
                                    ori | static_cast<std::uint32_t>(value >> 16 & 0xFFFF), dsll, ori | static_cast<std::uint32_t>(value & 0xFFFF)};
    for (std::uint32_t k = 0; k < 6; ++k) load_test::put(bytes, at(address + 4 * k), words[k], 4);
  };
  wideConstant(0x1580, 5, 0xAAAABBBBCCCCDDDDull);
  wideConstant(0x15A0, 9, 0x8111222233334444ull);   // a `lui` with its top bit set: the sign it extends is shifted out
  // Three constants with one word each of the wrong shape, for the refusals below: the middle `ori` (word 3) on another register (0x15C0), a `dsll 8` (word 2, shift 8 instead of 16) (0x15E0), and a `lui` whose rs field is not 0 (0x1600).
  wideConstant(0x15C0, 5, 0x1111222233334444ull);
  load_test::put(bytes, at(0x15C0 + 12), 0x0D << 26 | 6 << 21 | 6 << 16 | 0x2222, 4);
  wideConstant(0x15E0, 5, 0x1111222233334444ull);
  load_test::put(bytes, at(0x15E0 + 8), 5 << 16 | 5 << 11 | 8 << 6 | 0x38, 4);
  wideConstant(0x1600, 5, 0x1111222233334444ull);
  load_test::put(bytes, at(0x1600), 0x0Fu << 26 | 1 << 21 | 5 << 16 | 0x1111, 4);
  auto image = ExecutableImage::parse(load_test::makeElf({{kBase, bytes}}));
  CHECK(image.ok());
  if (!image.ok()) return;
  EndingRelease release;
  release.cardTable = 0x1000;
  release.cardStrips = 0x1400;
  release.crewPieces = 0x1500;
  release.crewTexture = {0x1580, 0x1594};
  release.tickerTexture = {0x15A0, 0x15B4};
  const auto tables = readEndingCardTables(image.value, release);
  CHECK(tables.ok());
  if (!tables.ok()) return;
  const EndingCardRecord& r = tables.value.records[5];
  CHECK(r.texture == 0x1005 && r.uvFirst == 0x00080008 + 5 && r.uvSecond == 0x04080808 + 5);
  CHECK(r.x == 50 && r.y == 51 && r.dx == 52 && r.dy == 53 && r.width == 54 && r.height == 55 && r.dwidth == 56 && r.dheight == 57);   // the halfwords in the table's order
  const EndingStrip& s = tables.value.strips[0];
  CHECK(s.texture == 0x2003740529425B00ull && s.uvFirst == 0x03280008 && s.uvSecond == 0x06080338 && s.width == 0x330 && s.height == 0x170 && s.pivotX == 0x8D0 && s.pivotY == -0x40);
  CHECK(tables.value.crew[2].uvFirst == 0x102 && tables.value.crew[2].uvSecond == 0x202 && tables.value.crew[2].x == 100 && tables.value.crew[1].dy == -0xE0);
  CHECK(tables.value.crewTexture == 0xAAAABBBBCCCCDDDDull && tables.value.tickerTexture == 0x8111222233334444ull);
  // Texture words whose instructions are not that shape are refused, naming them: a row whose last `ori` is not 20 bytes on, one that starts on an `ori` (its fifth word an `ori` of the next constant's register), one that starts on a word that is no `lui`, a middle `ori` on another register, a `dsll` of 8, a `lui` with a nonzero rs.
  for (const CodeConstant wrong : {CodeConstant{0x1580, 0x1590}, CodeConstant{0x1584, 0x1598}, CodeConstant{0x1578, 0x158C}, CodeConstant{0x15C0, 0x15D4}, CodeConstant{0x15E0, 0x15F4}, CodeConstant{0x1600, 0x1614}}) {
    EndingRelease bad = release;
    bad.crewTexture = wrong;
    const auto refused = readEndingCardTables(image.value, bad);
    CHECK(!refused.ok() && refused.error.find("texture words") != std::string::npos);
  }
  // A table the image does not hold is refused, naming the cards.
  release.cardTable = 0x9000;
  const auto lacking = readEndingCardTables(image.value, release);
  CHECK(!lacking.ok() && lacking.error.find("title cards") != std::string::npos);
}

void testGlowSheet() {
  // The grid tile laid 16 by 12 times: alpha 0xC0 inside (a factor of 1.5: byte 191) and 0x60 on every fourth row and column (0.75: byte 96), colour 0.
  const RgbaSheet sheet = endingGlowSheet();
  CHECK(sheet.width == 256 && sheet.height == 192 && sheet.rgba.size() == std::size_t{256} * 192 * 4);
  const auto alpha = [&](std::uint32_t x, std::uint32_t y) { return sheet.rgba[(std::size_t{y} * sheet.width + x) * 4 + 3]; };
  CHECK(alpha(1, 1) == 191 && alpha(2, 3) == 191 && alpha(0, 1) == 96 && alpha(1, 4) == 96 && alpha(4, 4) == 96);
  CHECK(alpha(16 + 1, 16 + 1) == 191 && alpha(16, 16) == 96);   // the next tile is the same
  CHECK(sheet.rgba[0] == 0 && sheet.rgba[1] == 0 && sheet.rgba[2] == 0);
}

}  // namespace

int main() {
  testCardTables();
  testGlowSheet();
  testChainReaders();
  testFontCut();
  if (g_failures != 0) return 1;
  std::printf("assets ending pictures: all checks passed\n");
  return 0;
}
