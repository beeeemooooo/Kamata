// The title's pictures as the executable holds them (src/assets/title_art.h) over a made-up run of packets: a 4-bit picture and its palette of 16, an 8-bit picture and its palette of 256, and a 24-bit
// colour picture. No byte of the game is in it; the real run is the disc test's (`kamatatool title-run`). What is protected: the run is found by its tag, a rectangle's pixels are read in the order the
// packets send them (a nibble a pixel, the low one first; a palette's entries by the chip's rule), a picture carries the block and the corner its transfer names, and a run that is not a plain sequence
// of pictures is refused.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/title_art.h"
#include "check.h"
#include "load_test_support.h"
#include "packet_run_support.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::packet_test;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kChain = kProgram + 0x20;

ReleaseInfo release() {
  ReleaseInfo info;
  info.title.artChain = kChain;
  return info;
}

// The executable with the run's tag at `kChain` and `packets` after it.
ExecutableImage imageOf(const std::vector<std::uint8_t>& packets, std::uint32_t kind = 1, std::size_t cut = 0) {
  std::vector<std::uint8_t> bytes(kChain - kProgram + 16, 0);
  load_test::put(bytes, kChain - kProgram, (packets.size() / 16) | (kind << 28), 4);
  bytes.insert(bytes.end(), packets.begin(), packets.end() - static_cast<std::ptrdiff_t>(cut));
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

std::vector<std::uint8_t> goodRun() {
  std::vector<std::uint8_t> run;
  transfer(run, 0x1A40, 0x14, 0, 16, 6, 2, {0x10, 0x32, 0x54, 0x76, 0x98, 0xBA});   // 4-bit: indices 0 to 11
  transfer(run, 0x2001, 0x00, 0, 0, 8, 2, palette(16, 0x1000));
  std::vector<std::uint8_t> eight(20);
  for (std::size_t i = 0; i < eight.size(); ++i) eight[i] = static_cast<std::uint8_t>(i * 13);
  transfer(run, 0x1B00, 0x13, 0, 0, 5, 4, eight);
  transfer(run, 0x2020, 0x00, 0, 0, 16, 16, palette(256, 0x2000));
  transfer(run, 0x1C00, 0x01, 16, 0, 2, 1, {1, 2, 3, 4, 5, 6});
  word(run, (std::uint64_t{1} << 60) | 1 | (1u << 15), 0xE);   // the closing write
  word(run, 1, 0x3F);
  return run;
}

}  // namespace

int main() {
  const ReleaseInfo info = release();
  const auto art = readTitleArt(imageOf(goodRun()), info);
  CHECK(art.ok());
  if (art.ok()) {
    CHECK(art.value.pictures.size() == 3);
    const RunPicture& strip = art.value.pictures[0];
    CHECK(strip.block == 0x1A40 && strip.paletteBlock == 0x2001 && strip.x == 0 && strip.y == 16);
    CHECK(strip.texture.indexed && strip.texture.width == 6 && strip.texture.height == 2 && strip.texture.indices.size() == 12);
    for (std::uint8_t i = 0; i < 12; ++i) CHECK(strip.texture.indices[i] == i);
    // A palette of 16 is sent as 8 x 2: entry 9 is the second word of the second row.
    CHECK(strip.texture.palette[0] == 0x1000 && strip.texture.palette[7] == 0x1007 && strip.texture.palette[9] == 0x1009 && strip.texture.palette[16] == 0);
    const RunPicture& logo = art.value.pictures[1];
    CHECK(logo.block == 0x1B00 && logo.paletteBlock == 0x2020 && logo.texture.indexed && logo.texture.indices.size() == 20 && logo.texture.indices[3] == 39);
    // A palette of 256 is read by the chip's rule: entries 8 to 15 are the words 16 to 23 of the transfer, and 16 to 23 the words 8 to 15.
    CHECK(logo.texture.palette[0] == 0x2000 && logo.texture.palette[8] == 0x2010 && logo.texture.palette[16] == 0x2008 && logo.texture.palette[255] == 0x20FF);
    const RunPicture& colour = art.value.pictures[2];
    CHECK(colour.block == 0x1C00 && colour.paletteBlock == 0 && colour.x == 16 && !colour.texture.indexed && colour.texture.colours.size() == 2);
    CHECK(colour.texture.colours[0] == 0x80030201u && colour.texture.colours[1] == 0x80060504u);
  }

  CHECK(!readTitleArt(imageOf(goodRun(), /*kind*/ 3), info).ok());        // not a tag whose data follows it
  CHECK(!readTitleArt(imageOf(goodRun(), 1, /*cut*/ 32), info).ok());     // the image ends before the run does
  ReleaseInfo elsewhere;
  elsewhere.title.artChain = kProgram + 0x100000;
  CHECK(!readTitleArt(imageOf(goodRun()), elsewhere).ok());               // no tag at the address

  std::vector<std::uint8_t> noPalette;
  transfer(noPalette, 0x1A40, 0x14, 0, 0, 4, 1, {0x10, 0x32});
  CHECK(!readTitleArt(imageOf(noPalette), info).ok());
  std::vector<std::uint8_t> shortPalette;
  transfer(shortPalette, 0x1A40, 0x14, 0, 0, 4, 1, {0x10, 0x32});
  transfer(shortPalette, 0x2000, 0x00, 0, 0, 4, 2, palette(8, 0));
  CHECK(!readTitleArt(imageOf(shortPalette), info).ok());
  std::vector<std::uint8_t> loosePalette;
  transfer(loosePalette, 0x2000, 0x00, 0, 0, 8, 2, palette(16, 0));
  CHECK(!readTitleArt(imageOf(loosePalette), info).ok());
  std::vector<std::uint8_t> otherMode;
  transfer(otherMode, 0x1A40, 0x02, 0, 0, 4, 1, {0, 0, 0, 0, 0, 0, 0, 0});
  CHECK(!readTitleArt(imageOf(otherMode), info).ok());
  std::vector<std::uint8_t> fromChip;
  transfer(fromChip, 0x1C00, 0x01, 0, 0, 1, 1, {1, 2, 3}, /*direction*/ 1);
  CHECK(!readTitleArt(imageOf(fromChip), info).ok());
  std::vector<std::uint8_t> shortData;
  transfer(shortData, 0x1C00, 0x01, 0, 0, 8, 8, {1, 2, 3});
  CHECK(!readTitleArt(imageOf(shortData), info).ok());
  std::vector<std::uint8_t> empty;
  word(empty, (std::uint64_t{1} << 60) | 1, 0xE);
  word(empty, 1, 0x3F);
  CHECK(!readTitleArt(imageOf(empty), info).ok());

  if (g_failures == 0) std::printf("assets_title_art_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
