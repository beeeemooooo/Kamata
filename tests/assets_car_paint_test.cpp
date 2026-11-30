// The paint of a car and the stream of its sections over made-up data (docs/formats/CAR_PAINT.md): the ramps of colour the paint writes into the palettes, the
// packets of the race number, the colour entry of the course pack, and the walk of a section's DMA chain into a GIF stream. No byte of the game is in it; the
// match against the game's own cars is the texture oracle test (assets_texture_oracle, "paint:").
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "assets/texture/car_paint.h"
#include "assets/texture/car_section_stream.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000;
constexpr std::uint32_t kGlyphTable = kProgram, kQuadwordTable = kProgram + 0x10, kOrderTable = kProgram + 0x20;
constexpr std::uint32_t kGlyphBases[3] = {kProgram + 0x1000, kProgram + 0x2000, kProgram + 0x3000};
constexpr std::uint8_t kGlyphQuadwords[3] = {2, 1, 1};
constexpr std::size_t kSectionBytes = 0x6A0, kFirstSection = 0x40;

const CarPaintRelease kRelease{kGlyphTable, kQuadwordTable, kOrderTable};

// The program's bytes: the glyph pointers, their sizes, the 30 ramp offsets (a permutation of word offsets that fit a palette) and the glyph pixels (each byte its address's low byte).
ExecutableImage makeImage() {
  std::vector<std::uint8_t> bytes(0x4000, 0);
  for (std::size_t i = 0; i < 3; ++i) {
    load_test::put(bytes, kGlyphTable - kProgram + 4 * i, kGlyphBases[i], 4);
    bytes[kQuadwordTable - kProgram + i] = kGlyphQuadwords[i];
  }
  for (std::size_t i = 0; i < 30; ++i) bytes[kOrderTable - kProgram + i] = static_cast<std::uint8_t>(i * 8);  // 0, 8, 16 ... 232 words: each ramp (8 words) fits
  for (std::size_t i = 0x1000; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>(i);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

// A texture file of six sections: the palette upload's room (0x440 bytes), a skipped block (a "cnt" of two quadwords and a "ref" to the section's first quadword),
// room for the four number packets, and the closing tag.
std::vector<std::uint8_t> makeFile() {
  std::vector<std::uint8_t> file(kFirstSection + 6 * kSectionBytes, 0);
  load_test::put(file, 0, 6, 4);
  for (std::size_t k = 0; k < 6; ++k) {
    const std::size_t start = kFirstSection + k * kSectionBytes;
    load_test::put(file, 4 + 4 * k, start, 4);
    for (std::size_t i = 0; i < 16; ++i) file[start + i] = static_cast<std::uint8_t>(0xA0 + k);  // the quadword the "ref" names
    const std::size_t block = start + 0x440;
    load_test::put(file, block, 0x10000002, 4);
    for (std::size_t i = 0; i < 32; ++i) file[block + 16 + i] = static_cast<std::uint8_t>(0xC0 + i);
    load_test::put(file, block + 0x30, 0x30000001, 4);  // "ref", one quadword, at the section's offset 0
    load_test::put(file, block + 0x40 + 4 * 0x80, 0x60000000, 4);
  }
  return file;
}

std::uint32_t word(const std::vector<std::uint8_t>& bytes, std::size_t at) {
  return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24;
}

CarPaint testPaint(std::optional<std::uint32_t> number) {
  CarPaint paint;
  paint.colours = {{{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {80, 160, 240}}};
  paint.number = number;
  return paint;
}

void testRamps() {
  const ExecutableImage image = makeImage();
  std::vector<std::uint8_t> file = makeFile();
  CHECK(paintCarTextureFile(file, testPaint(std::nullopt), image, kRelease).ok());
  // Section 0, step 0 (alpha 0x80), ramp 0 (colours 0 to 2) at order[0] = word 0: word i is ((c0 * (8 - i)) >> 3) + ((c2 * i) >> 3) per channel.
  const std::size_t palette = kFirstSection + 0x40;
  for (std::uint32_t i = 0; i < 8; ++i) {
    CHECK(file[palette + 4 * i + 0] == ((255 * (8 - i)) >> 3));
    CHECK(file[palette + 4 * i + 1] == 0);
    CHECK(file[palette + 4 * i + 2] == ((255 * i) >> 3));
    CHECK(file[palette + 4 * i + 3] == 0x80);
  }
  // Ramp 3 (colours 3 to 0) at order[3] = word 24: each share is cut on its own (80 and 160 and 240 do not divide by 8 after the weights).
  const std::size_t ramp3 = palette + 24 * 4;
  CHECK(file[ramp3 + 4 * 3 + 0] == (((80 * 5) >> 3) + ((255 * 3) >> 3)) && file[ramp3 + 4 * 3 + 1] == ((160 * 5) >> 3) && file[ramp3 + 4 * 3 + 2] == ((240 * 5) >> 3));
  // The alpha steps are 0x80, 0x60, 0x40, 0x20 and 0: step 1 starts at order[6] = 48 words of 4 bytes, step 4 at order[24].
  CHECK(file[palette + 48 * 4 + 3] == 0x60 && file[palette + 96 * 4 + 3] == 0x40 && file[palette + 144 * 4 + 3] == 0x20);
  CHECK(file[palette + 24 * 8 * 4 + 3] == 0 && file[palette + 24 * 8 * 4] == 255);
  const std::size_t secondPalette = kFirstSection + 4 * kSectionBytes + 0x40;
  CHECK(file[secondPalette + 3] == 0x80 && file[secondPalette] == 255);
  const std::size_t noSecond = kFirstSection + 2 * kSectionBytes + 0x40;
  CHECK(file[noSecond] == 255);  // section 2 has its own palette painted
  CHECK(file[kFirstSection + 5 * kSectionBytes + 0x40] == 255);  // section 5 is the second palette of section 1
  // Nothing outside the palettes is touched when there is no number, and with one nothing outside the palettes and the packets: the header, the palette uploads'
  // setup quadwords and the closing tags stay.
  CHECK(word(file, kFirstSection + 0x440 + 0x40) == 0);
  std::vector<std::uint8_t> numbered = makeFile();
  CHECK(paintCarTextureFile(numbered, testPaint(47), image, kRelease).ok());
  const std::vector<std::uint8_t> blank = makeFile();
  for (std::size_t k = 0; k < 6; ++k) {
    const std::size_t start = kFirstSection + k * kSectionBytes;
    for (std::size_t i = 0; i < 0x40; ++i) CHECK(numbered[start + i] == blank[start + i]);  // the setup quadwords of the upload
    for (std::size_t i = 0x440; i < 0x440 + 0x40; ++i) CHECK(numbered[start + i] == blank[start + i]);  // the skipped block
    for (std::size_t i = 0x440 + 0x40 + 4 * 0x80; i < kSectionBytes; ++i) CHECK(numbered[start + i] == blank[start + i]);  // the closing tag
  }
  for (std::size_t i = 0; i < kFirstSection; ++i) CHECK(numbered[i] == blank[i]);
}

void testNumber() {
  const ExecutableImage image = makeImage();
  std::vector<std::uint8_t> file = makeFile();
  CHECK(paintCarTextureFile(file, testPaint(47), image, kRelease).ok());
  const std::size_t packets = kFirstSection + 0x440 + 0x40;  // section 0: after the skipped block
  const std::uint32_t digits[4] = {7, 4, 7, 4};              // two passes of the number's two digits, the lowest first
  for (std::size_t p = 0; p < 4; ++p) {
    const std::size_t at = packets + 0x80 * p;
    CHECK(word(file, at) == 0x10000006 && word(file, at + 4) == 0 && word(file, at + 8) == 0 && word(file, at + 12) == 0);
    CHECK(word(file, at + 0x60) == (kGlyphQuadwords[0] | 0x8000u));
    CHECK(word(file, at + 0x70) == (kGlyphQuadwords[0] | 0x30000000u));
    CHECK(word(file, at + 0x74) == kGlyphQuadwords[0] * digits[p] * 16 + kGlyphBases[0]);
  }
  // Section 1 uses its own glyph table entry; section 3 has no number.
  CHECK(word(file, kFirstSection + kSectionBytes + 0x440 + 0x40 + 0x74) == kGlyphQuadwords[1] * 7 * 16 + kGlyphBases[1]);
  CHECK(word(file, kFirstSection + 3 * kSectionBytes + 0x440 + 0x40) == 0);
  // A number of three digits shows its two lowest.
  std::vector<std::uint8_t> big = makeFile();
  CHECK(paintCarTextureFile(big, testPaint(305), image, kRelease).ok());
  CHECK(word(big, packets + 0x74) == kGlyphQuadwords[0] * 5 * 16 + kGlyphBases[0] && word(big, packets + 0x80 + 0x74) == kGlyphQuadwords[0] * 0 * 16 + kGlyphBases[0]);
}

void testStream() {
  const ExecutableImage image = makeImage();
  std::vector<std::uint8_t> file = makeFile();
  CHECK(paintCarTextureFile(file, testPaint(47), image, kRelease).ok());
  const auto stream = carSectionStream(file, 0, image);
  CHECK(stream.ok());
  if (!stream.ok()) return;
  // 32 bytes of the "cnt", 16 of the "ref" to the section's start, then four packets of 96 bytes and a glyph of two quadwords each.
  CHECK(stream.value.size() == 32 + 16 + 4 * (96 + 32));
  CHECK(stream.value[0] == 0xC0 && stream.value[31] == 0xDF && stream.value[32] == 0xA0 && stream.value[47] == 0xA0);
  const std::size_t first = 48 + 96;  // the first packet's glyph: the pixels of the digit 7
  const std::uint32_t at = kGlyphBases[0] + kGlyphQuadwords[0] * 7 * 16;
  CHECK(stream.value[first] == static_cast<std::uint8_t>(at - kProgram) && stream.value[first + 31] == static_cast<std::uint8_t>(at - kProgram + 31));
  // Refusals: a section that is not one, a tag of another kind, a block the executable does not hold, a chain that never closes.
  CHECK(!carSectionStream(file, 6, image).ok());
  std::vector<std::uint8_t> odd = file;
  load_test::put(odd, kFirstSection + 0x440, 0x50000002, 4);
  CHECK(!carSectionStream(odd, 0, image).ok());
  std::vector<std::uint8_t> outside = file;
  load_test::put(outside, kFirstSection + 0x440 + 0x40 + 0x74, 0x900000, 4);  // an address past the program's bytes
  CHECK(!carSectionStream(outside, 0, image).ok());
  std::vector<std::uint8_t> open = file;
  load_test::put(open, kFirstSection + 5 * kSectionBytes + 0x440 + 0x40 + 4 * 0x80, 0x1000FFFF, 4);  // the closing tag becomes a "cnt" of 65,535 quadwords: it runs past the file
  CHECK(!carSectionStream(open, 5, image).ok());
}

void testRefusals() {
  const ExecutableImage image = makeImage();
  std::vector<std::uint8_t> file = makeFile();
  std::vector<std::uint8_t> five = file;
  load_test::put(five, 0, 5, 4);
  CHECK(!paintCarTextureFile(five, testPaint(1), image, kRelease).ok());
  std::vector<std::uint8_t> unordered = file;
  load_test::put(unordered, 4 + 4 * 2, kFirstSection, 4);
  CHECK(!paintCarTextureFile(unordered, testPaint(1), image, kRelease).ok());
  CHECK(!paintCarTextureFile(file, testPaint(1), image, {kGlyphTable, kQuadwordTable, 0x900000}).ok());  // the ramp order is not in the executable
  CHECK(!paintCarTextureFile(file, testPaint(1), image, {0x900000, kQuadwordTable, kOrderTable}).ok());  // nor the glyph pointers
}

void testColourEntry() {
  CHECK(carColourEntry(6, 0, 1).ok() && carColourEntry(6, 0, 1).value == 109);
  CHECK(carColourEntry(11, 2, 2).value == 11 * 18 + 6 + 2);
  CHECK(carColourEntry(12, 0, 0).value == 216 && carColourEntry(13, 1, 2).value == 6 + 216 + 2);  // the later models have no variant of their own
  CHECK(!carColourEntry(4, 0, -1).ok());  // the player's own colours are not in the table
  CHECK(!carColourEntry(17, 0, 40).ok());  // past the pack's 252 entries
  CHECK(!carColourEntry(-1, 0, 0).ok());
}

}  // namespace

int main() {
  testRamps();
  testNumber();
  testStream();
  testRefusals();
  testColourEntry();
  std::printf("%s\n", g_failures == 0 ? "car paint test OK" : "car paint test FAILED");
  return g_failures == 0 ? 0 : 1;
}
