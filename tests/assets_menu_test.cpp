// The menus' readers over made-up data (docs/formats/MENU_ART.md): the string reader, the sprite records the HUD and the menus share, the colour table, the font names and the pack description. No byte of the game is in it; the match against the game's own files is `kamatatool menu-art` over the user's disc (test assets_menu_disc).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/sprite_sheet.h"
#include "assets/image_string.h"
#include "assets/inline_label.h"
#include "assets/menu/menu_blocks.h"
#include "assets/menu/menu_colours.h"
#include "assets/menu/menu_font.h"
#include "assets/menu/menu_mode_picture.h"
#include "assets/menu/menu_tables.h"
#include "assets/release.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000;

ExecutableImage imageOf(const std::vector<std::uint8_t>& bytes) {
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void putText(std::vector<std::uint8_t>& bytes, std::size_t at, const std::string& text) {
  for (std::size_t i = 0; i < text.size(); ++i) bytes[at + i] = static_cast<std::uint8_t>(text[i]);
}

void testString() {
  std::vector<std::uint8_t> bytes(0x100, 0xAA);
  putText(bytes, 0x10, "OPTIONS");
  bytes[0x17] = 0;
  bytes[0x20] = 0;   // an empty string
  putText(bytes, 0x30, "A\x07" "B\n");
  bytes[0x34] = 0;   // the text routine's control codes stay
  const ExecutableImage image = imageOf(bytes);
  ImageReader reader(image);
  const auto text = readImageString(reader, kProgram + 0x10);
  CHECK(text.ok() && text.value == "OPTIONS");
  const auto empty = readImageString(reader, kProgram + 0x20);
  CHECK(empty.ok() && empty.value.empty());
  const auto control = readImageString(reader, kProgram + 0x30);
  CHECK(control.ok() && control.value == std::string("A\x07" "B\n"));
  CHECK(reader.status().ok());
  ImageReader unended(image);
  CHECK(!readImageString(unended, kProgram + 0x40, 8).ok());   // no end within 8 bytes
  ImageReader outside(image);
  CHECK(!readImageString(outside, kProgram + 0xF8).ok());     // runs off the segment before an end
  CHECK(!outside.status().ok());
}

void testSpriteRecords() {
  std::vector<std::uint8_t> bytes(0x100, 0);
  for (std::uint32_t i = 0; i < 3; ++i) {
    const std::size_t at = 0x20 + 24 * i;
    load_test::put(bytes, at, 0x1111 + i, 4);
    load_test::put(bytes, at + 4, 0x2222 + i, 4);
    for (std::uint32_t f = 0; f < 6; ++f) load_test::put(bytes, at + 8 + 2 * f, i == 1 && f == 1 ? 0xFFF0u : 10 * (f + 1) + i, 2);   // sprite 1 has y = -16
  }
  const ExecutableImage image = imageOf(bytes);
  const auto sprites = readSpriteRecords(image, kProgram + 0x20, 3);
  CHECK(sprites.ok() && sprites.value.size() == 3);
  if (!sprites.ok() || sprites.value.size() != 3) return;
  CHECK(sprites.value[2].texture == ((std::uint64_t{0x2224} << 32) | 0x1113));
  CHECK(sprites.value[1].y == -16 && sprites.value[1].x == 11);
  CHECK(sprites.value[0].width == 50 && sprites.value[0].height == 60 && sprites.value[0].u == 30 && sprites.value[0].v == 40);
  CHECK(!readSpriteRecords(image, kProgram + 0x20, 20).ok());   // past the segment
}

void testColours() {
  MenuRelease release;
  release.colourOffset = 0x20;
  std::vector<std::uint8_t> entry(0x20 + 12, 0x5A);   // a header, then three words
  load_test::put(entry, 0x20, 0x80335577u, 4);
  load_test::put(entry, 0x24, 0x00000001u, 4);
  load_test::put(entry, 0x28, 0xFF102030u, 4);
  const auto colours = readMenuColoursFrom(entry, release);
  CHECK(colours.ok() && colours.value.words.size() == 3);
  if (!colours.ok() || colours.value.words.size() != 3) return;
  CHECK(colours.value.at(0) == 0x80335577u && colours.value.at(1) == 1 && colours.value.at(2) == 0xFF102030u);
  CHECK(colours.value.at(3) == 0 && colours.value.at(1000) == 0);   // past the table
  entry.push_back(0);
  CHECK(!readMenuColoursFrom(entry, release).ok());                  // not whole words
  CHECK(!readMenuColoursFrom(std::vector<std::uint8_t>(0x20, 0), release).ok());   // no word at all
}

void testFontNames() {
  const auto plain = menuFontName(5);
  CHECK(plain.ok() && plain.value.descriptor == 5 && !plain.value.fixedPoint);
  const auto fixed = menuFontName(105);
  CHECK(fixed.ok() && fixed.value.descriptor == 5 && fixed.value.fixedPoint);
  CHECK(menuFontName(22).ok() && !menuFontName(100).ok() && !menuFontName(23).ok() && !menuFontName(99).ok() && menuFontName(122).ok() && !menuFontName(123).ok() && !menuFontName(-1).ok());
}

void testPack() {
  // Two sections: the first begins with a relocation table (count 2, offsets 12 and 16), the second is plain bytes.
  // The pack: a count and two offsets (12 bytes), section 0 at 12 (20 bytes), section 1 at 32 (8 bytes).
  std::vector<std::uint8_t> pack(12 + 20 + 8, 0);
  load_test::put(pack, 0, 2, 4);
  load_test::put(pack, 4, 12, 4);
  load_test::put(pack, 8, 32, 4);
  load_test::put(pack, 12, 2, 2);        // section 0: count 2
  load_test::put(pack, 14, 2, 2);        // the loader's second halfword
  load_test::put(pack, 16, 12, 4);       // offsets into the section
  load_test::put(pack, 20, 16, 4);
  const auto described = describeMenuPack(526, pack);
  CHECK(described.ok() && described.value.entry == 526 && described.value.sections.size() == 2);
  if (!described.ok() || described.value.sections.size() != 2) return;
  CHECK(described.value.sections[0].bytes == 20 && described.value.sections[0].relocationCount == 2 && !described.value.sections[0].chain);
  CHECK(described.value.sections[1].bytes == 8 && described.value.sections[1].relocationCount == 0 && !described.value.sections[1].chain);
  CHECK(!describeMenuPack(1, std::vector<std::uint8_t>{1, 0}).ok());   // not a pack
}

void testCellWritten() {
  CpuTexture zeros, ones;
  for (CpuTexture* t : {&zeros, &ones}) {
    t->width = 4;
    t->height = 4;
    t->indexed = true;
    t->indices.assign(16, 3);
  }
  ones.indices[5] = 9;   // texel (1, 1) differs: not written
  SpriteRecord cell;
  cell.u = 2;
  cell.v = 0;
  cell.width = 2;
  cell.height = 4;
  CHECK(cellWritten(zeros, ones, cell));    // the cell at the right is the same in both fills
  cell.u = 0;
  CHECK(!cellWritten(zeros, ones, cell));   // the cell at the left has the texel that differs
  cell.u = 3;
  CHECK(!cellWritten(zeros, ones, cell));   // reaches outside the picture
  ones.palette[1] = 1;
  cell.u = 2;
  CHECK(!cellWritten(zeros, ones, cell));   // the palette differs
}

void testInlineLabel() {
  // A function that stores two labels into its frame, 12 bytes apart: "ABC" at 0x10($sp) and "DE" at 0x1C($sp), the first made by lui and ori, the second by ori alone.
  const std::uint32_t code[] = {0x3C080043u, 0x35084241u, 0xAFA80010u, 0x34094544u, 0xAFA9001Cu, 0x03E00008u, 0x00000000u};
  std::vector<std::uint8_t> bytes(0x200, 0);
  for (std::size_t i = 0; i < sizeof code / sizeof code[0]; ++i) load_test::put(bytes, 0x100 + 4 * i, code[i], 4);
  const ExecutableImage image = imageOf(bytes);
  const auto first = readInlineLabel(image, kProgram + 0x100, 1);
  CHECK(first.ok() && first.value == "ABC");
  const auto second = readInlineLabel(image, kProgram + 0x100, 2);
  CHECK(second.ok() && second.value == "DE");
  CHECK(!readInlineLabel(image, kProgram + 0x100, 3).ok());     // no store reaches slot 3
  CHECK(!readInlineLabel(image, kProgram + 0x100, 0).ok());     // slot 0 names nothing
  CHECK(!readInlineLabel(image, kProgram + 0x180, 1).ok());     // a function that stores nothing
  CHECK(!readInlineLabel(image, kProgram + 0x400, 1).ok());     // not in the image
  // Labels 9 bytes apart ("AB" at 0x10, "CD" at 0x19: the class list's spacing), then a call: what follows the call is not read.
  const std::uint32_t packed[] = {0x34084241u, 0xA7A80010u, 0xA3A00012u, 0x34094443u, 0xA7A90019u, 0x0C000000u, 0x00000000u, 0x340A4645u, 0xA7AA0020u, 0x03E00008u, 0x00000000u};
  std::vector<std::uint8_t> packedBytes(0x200, 0);
  for (std::size_t i = 0; i < sizeof packed / sizeof packed[0]; ++i) load_test::put(packedBytes, 0x100 + 4 * i, packed[i], 4);
  const ExecutableImage packedImage = imageOf(packedBytes);
  const auto a = readInlineLabel(packedImage, kProgram + 0x100, 1);
  const auto b = readInlineLabel(packedImage, kProgram + 0x100, 2);
  CHECK(a.ok() && a.value == "AB");
  CHECK(b.ok() && b.value == "CD");
  CHECK(!readInlineLabel(packedImage, kProgram + 0x100, 3).ok());   // "EF" is stored after the call: not a label of the opening
  // Labels copied from the executable's data (the class list's way): lui/addiu make the address 0x180 of the program, ldl/ldr load the doubleword there ("GHI\0JK\0\0"), sdl/sdr store it at 0x20($sp);
  // then (the main menu's last label) lwl/lwr load the word at 0x188 ("LM]\0") and swl/swr store it at 0x28($sp).
  const std::uint32_t copied[] = {0x3C080000u | (kProgram >> 16), 0x25080180u, 0x69090007u, 0x6D090000u, 0xB3A90027u, 0xB7A90020u,
                                  0x890A000Bu, 0x990A0008u, 0xABAA002Bu, 0xBBAA0028u, 0x03E00008u, 0x00000000u};
  std::vector<std::uint8_t> copiedBytes(0x200, 0);
  for (std::size_t i = 0; i < sizeof copied / sizeof copied[0]; ++i) load_test::put(copiedBytes, 0x100 + 4 * i, copied[i], 4);
  const char data[] = {'G', 'H', 'I', 0, 'J', 'K', 0, 0, 'L', 'M', ']', 0};
  for (std::size_t i = 0; i < sizeof data; ++i) copiedBytes[0x180 + i] = static_cast<std::uint8_t>(data[i]);
  const ExecutableImage copiedImage = imageOf(copiedBytes);
  const auto g = readInlineLabel(copiedImage, kProgram + 0x100, 1);
  const auto j = readInlineLabel(copiedImage, kProgram + 0x100, 2);
  CHECK(g.ok() && g.value == "GHI");
  CHECK(j.ok() && j.value == "JK");
  const auto l = readInlineLabel(copiedImage, kProgram + 0x100, 3);
  CHECK(l.ok() && l.value == "LM]");}

// A made-up pack of the mode pictures' shape: 17 sections (three small tables, 14 groups); group `item` holds 60 offsets after a skipped word, and each frame's streams are (value, count) pairs.
void putWord(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (8 * i));
}

void testModePicture() {
  constexpr std::uint32_t kSections = 17, kSectionBytes = 0x1000, kHeader = 4 + 4 * kSections;
  std::vector<std::uint8_t> big(kHeader + kSections * kSectionBytes, 0);
  putWord(big, 0, kSections);
  for (std::uint32_t s = 0; s < kSections; ++s) putWord(big, 4 + 4 * s, kHeader + s * kSectionBytes);
  const std::size_t g = kHeader + 5 * kSectionBytes;   // item 2 is section 5
  putWord(big, g + 4 + 4 * 7, 0x100);                  // frame 7's streams, from the section's start: 0x19000 pixels of index 3 in runs of 256, then the palette whose word 3 is 0x80402010
  std::size_t p = g + 0x100;
  for (std::size_t left = 0x19000; left > 0;) {
    const std::size_t run = left < 256 ? left : 256;
    big[p++] = 3;
    big[p++] = static_cast<std::uint8_t>(run - 1);
    left -= run;
  }
  // palette: bytes 12..15 are word 3 = 0x80402010 (red 0x10, green 0x20, blue 0x40, alpha 0x80): runs of 12 zeros, the four bytes, then 1008 zeros
  const std::uint8_t palette[] = {0, 11, 0x10, 0, 0x20, 0, 0x40, 0, 0x80, 0, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0xEF};
  for (const std::uint8_t b : palette) big[p++] = b;
  const auto picture = decodeModePicture(big, 2, 7);
  CHECK(picture.ok());
  if (!picture.ok()) return;
  CHECK(picture.value.indices.size() == 640u * 160u);
  CHECK(picture.value.indices.front() == 3 && picture.value.indices.back() == 3);
  CHECK(picture.value.palette[3] == 0x80402010u);
  CHECK(picture.value.palette[0] == 0u);
  const RgbaSheet sheet = modePictureSheet(picture.value, false);
  CHECK(sheet.width == 640 && sheet.height == 160 && sheet.rgba.size() == 640u * 160u * 4u);
  CHECK(sheet.rgba[0] == 0x10 && sheet.rgba[1] == 0x20 && sheet.rgba[2] == 0x40 && sheet.rgba[3] == 0xFF);   // the game's alpha 0x80 is opaque
  const RgbaSheet swapped = modePictureSheet(picture.value, true);   // 0x274528: red and green exchanged
  CHECK(swapped.rgba[0] == 0x20 && swapped.rgba[1] == 0x10 && swapped.rgba[2] == 0x40);
  // Playtest 5: the palette is sent as a 16 by 16 picture and the chip reads entry e from the slot with bits 3 and 4 of e exchanged (8 to 15 with 16 to 23), so a picture's index 8 shows word 16. The oracle's frames
  // of the Design item show the rainbow's green and orange where the linear read gave grey and tan.
  ModePicture swizzled;
  swizzled.indices = {7, 8, 15, 16, 23, 24, 3};
  for (std::size_t i = 0; i < swizzled.palette.size(); ++i) swizzled.palette[i] = 0x80000000u | static_cast<std::uint32_t>(i);   // red = the word's own number
  const RgbaSheet slots = modePictureSheet(swizzled, false);
  const std::uint8_t expectedRed[] = {7, 16, 23, 8, 15, 24, 3};   // the word each index is read from
  for (std::size_t i = 0; i < swizzled.indices.size(); ++i) CHECK(slots.rgba[4 * i] == expectedRed[i]);
  CHECK(!decodeModePicture(big, 14, 0).ok());     // no such item
  CHECK(!decodeModePicture(big, 2, 60).ok());     // no such frame
  putWord(big, g + 4 + 4 * 9, 0xFFFFFF);
  CHECK(!decodeModePicture(big, 2, 9).ok());      // a pointer past the pack
  putWord(big, g + 4 + 4 * 10, kSections * kSectionBytes - 8);
  CHECK(!decodeModePicture(big, 2, 10).ok());     // a stream that ends before its picture is full
}

// The kit's small tables read by the release row's addresses: made-up bytes at made-up addresses (the row of a real release is checked against the disc by `menu-art`).
void testMenuTables() {
  std::vector<std::uint8_t> bytes(0x2000, 0);
  const auto word = [&](std::uint32_t at, std::uint32_t v) { load_test::put(bytes, at, v, 4); };
  ReleaseInfo release;
  MenuTableRelease& a = release.menu.tables;
  a = {kProgram + 0x000, kProgram + 0x100, kProgram + 0x120, kProgram + 0x400, kProgram + 0x600, kProgram + 0x800, kProgram + 0xE00, kProgram + 0xF00,
       kProgram + 0xF80, kProgram + 0xFA0, kProgram + 0xFC0, kProgram + 0x1100, kProgram + 0x1400};
  for (std::uint32_t i = 0; i < 20; ++i) word(i * 4, 2 * i + 1);
  word(0x100, 0x461C4000);   // 10000.0f
  word(0x120 + 4 * 10, 0x3C);   // hint row 1, word 1
  word(0x400 + 4 * 2, 0x40000000);   // the advance of the character 2 (font 0): 2.0f; a byte of 0xFE is -2: the entry before
  word(0x400 - 8, 0x3F800000);
  word(0x600, 0x3F000000);
  bytes[0x800 + 0x60 + 5] = 0xFD;   // font 1, character 5: -3
  bytes[0xE00 + 2] = 7;
  bytes[0xF00] = 'Q';
  const char* team = "TEAM";
  for (int i = 0; i < 5; ++i) bytes[0xF80 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(team[i]);
  bytes[0xF80 + 6] = 'X';   // past the terminator: not kept
  bytes[0x1100 + 12 * 3 + 2] = 9;
  bytes[0x1400 + 3] = '|';
  const ExecutableImage image = imageOf(bytes);
  const auto tables = readMenuTables(image, release);
  CHECK(tables.ok());
  if (!tables.ok()) return;
  const MenuTableData& t = tables.value;
  CHECK(t.gauge[0] == 1 && t.gauge[19] == 39);
  CHECK(t.gaugeDivisor == 10000.0f);
  CHECK(t.hintSprites[1][1] == 0x3C && t.hintSprites[0][0] == 0);
  CHECK(t.profileAdvance[2] == 2.0f && t.profileAdvance[0xFE] == 1.0f);   // a byte is a signed offset: 0xFE reads two floats before the table
  CHECK(t.profileScale == 0.5f);
  CHECK(t.textAdvance[1][5] == -3 && t.textNarrow[1] == 7);
  CHECK(t.keyboard[0] == 'Q');
  CHECK(t.defaultTeamName[3] == 'M' && t.defaultTeamName[4] == 0 && t.defaultTeamName[6] == 0);
  CHECK(t.carRows[3][1] == 9);
  CHECK(t.statusSpinner[3] == '|');
  a.gauge = 0x50000000;   // not in the image: the first address that cannot be answered fails the read
  CHECK(!readMenuTables(image, release).ok());
  a.gauge = kProgram;
  word(0x100, 0);
  CHECK(!readMenuTables(imageOf(bytes), release).ok());   // a divisor that is not positive
}

}  // namespace

int main() {
  testMenuTables();
  testModePicture();
  testString();
  testSpriteRecords();
  testColours();
  testFontNames();
  testPack();
  testCellWritten();
  testInlineLabel();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
