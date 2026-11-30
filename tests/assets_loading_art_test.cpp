// The "Now Loading" screen's words and picture as the executable holds them (src/assets/loading_art.h) over made-up data: a run of packets with a 4-bit picture of 496 x 32 and its palette of 16, a table of
// ten pieces of 32 bytes, a curve of four rows of four floats and three floats below the global pointer. No byte of the game is in it; the real values are the disc test's (`kamatatool loading-draw`).
// What is protected: each word is read from the place the release row names, a piece's texture word must name the run's picture, and a table or a curve that cannot be meant is refused.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "assets/loading_art.h"
#include "check.h"
#include "load_test_support.h"
#include "packet_run_support.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::packet_test;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kChain = kProgram + 0x20, kPieces = kProgram + 0x4000, kCurve = kProgram + 0x4400, kGp = kProgram + 0x5000, kSize = 0x5100;
constexpr std::uint32_t kBlock = 0x1A40, kPaletteBlock = 0x1C00;
constexpr std::uint64_t kTexture = kBlock | (std::uint64_t{kPaletteBlock} << 37);

ReleaseInfo release() {
  ReleaseInfo info;
  info.loader.globalPointer = kGp;
  info.loading = {.artChain = kChain, .pieceTable = kPieces, .curve = kCurve, .scaleStep = 0x40, .scaleBase = 0x3C, .growStep = 0x38};
  return info;
}

void putFloat(std::vector<std::uint8_t>& bytes, std::uint32_t address, float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, 4);
  load_test::put(bytes, address - kProgram, bits, 4);
}

// What a test may spoil: the picture's size, a piece's texture word and size, the curve's second row.
struct Variant {
  std::uint32_t pictureWidth = 496, pictureHeight = 32;
  std::uint64_t texture = kTexture;
  std::int16_t pieceWidth = 656;
  float spanOfRow1 = 12.0f, keyOfRow2 = 16.0f, scaleBase = 0.8f;
};

ExecutableImage imageOf(const Variant& v = {}) {
  std::vector<std::uint8_t> run;
  std::vector<std::uint8_t> texels(v.pictureWidth * v.pictureHeight / 2, 0x21);
  transfer(run, kBlock, 0x14, 0, 0, v.pictureWidth, v.pictureHeight, texels, 0, 8);
  transfer(run, kPaletteBlock, 0x00, 0, 0, 8, 2, palette(16, 0x80FFFFFF));
  word(run, (std::uint64_t{1} << 60) | 1 | (1u << 15), 0xE);
  word(run, 1, 0x3F);
  std::vector<std::uint8_t> bytes(kSize, 0);
  load_test::put(bytes, kChain - kProgram, (run.size() / 16) | (1u << 28), 4);
  std::copy(run.begin(), run.end(), bytes.begin() + (kChain - kProgram) + 16);
  for (std::uint32_t i = 0; i < kLoadingPieces; ++i) {
    const std::uint32_t at = kPieces - kProgram + 32 * i;
    load_test::put(bytes, at, v.texture, 8);
    const std::int16_t words[9] = {static_cast<std::int16_t>(16 * i), 32, i == 3 ? v.pieceWidth : static_cast<std::int16_t>(480), 352, 240, 192, static_cast<std::int16_t>(0x7800 + 8 * i), static_cast<std::int16_t>(0x8010), static_cast<std::int16_t>(2 * i)};
    for (std::uint32_t k = 0; k < 9; ++k) load_test::put(bytes, at + 8 + 2 * k, static_cast<std::uint16_t>(words[k]), 2);
  }
  const float curve[16] = {0.02f, 7.5f, 0, 0, 0.1f, 4.0f, v.spanOfRow1, 12.0f, 3.0f, 1.5f, 4.0f, v.keyOfRow2, 1.0f, 0.5f, 4.0f, 20.0f};
  for (std::uint32_t i = 0; i < 16; ++i) putFloat(bytes, kCurve + 4 * i, curve[i]);
  putFloat(bytes, kGp - 0x40, 1.0f / 300.0f);
  putFloat(bytes, kGp - 0x3C, v.scaleBase);
  putFloat(bytes, kGp - 0x38, 1.0f / 300.0f);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

int main() {
  const ReleaseInfo info = release();
  const auto art = readLoadingArt(imageOf(), info);
  CHECK(art.ok());
  if (!art.ok()) std::printf("%s\n", art.error.c_str());
  if (art.ok()) {
    const RunPicture& picture = art.value.picture;
    CHECK(picture.block == kBlock && picture.paletteBlock == kPaletteBlock && picture.texture.indexed && picture.texture.width == 496 && picture.texture.height == 32);
    CHECK(picture.texture.indices.size() == 496 * 32 && picture.texture.indices[0] == 1 && picture.texture.indices[1] == 2 && picture.texture.palette[15] == 0x80FFFFFF + 15);
    const LoadingWords& words = art.value.words;
    CHECK(words.pieces[0].u == 0 && words.pieces[3].u == 48 && words.pieces[3].v == 32 && words.pieces[3].width == 656 && words.pieces[3].height == 352);
    CHECK(words.pieces[3].anchorX == 240 && words.pieces[3].anchorY == 192 && words.pieces[3].centreX == 0x7800 + 24 && words.pieces[3].centreY == 0x8010 && words.pieces[9].threshold == 18);
    CHECK(words.curve[0][0] == 0.02f && words.curve[0][1] == 7.5f && words.curve[1][2] == 12.0f && words.curve[2][3] == 16.0f && words.curve[3][1] == 0.5f);
    CHECK(words.scaleStep == 1.0f / 300.0f && words.scaleBase == 0.8f && words.growStep == 1.0f / 300.0f);
  }

  CHECK(!readLoadingArt(imageOf(), [&] { ReleaseInfo r = info; r.loading.artChain = kProgram + 0x100000; return r; }()).ok());   // no tag at the address
  Variant narrow;
  narrow.pictureWidth = 32;
  CHECK(!readLoadingArt(imageOf(narrow), info).ok());   // the pieces read past the picture
  Variant elsewhere;
  elsewhere.texture = kBlock | (std::uint64_t{0x2000} << 37);
  CHECK(!readLoadingArt(imageOf(elsewhere), info).ok());   // the texture word names another palette
  Variant empty;
  empty.pieceWidth = 0;
  CHECK(!readLoadingArt(imageOf(empty), info).ok());
  Variant flat;
  flat.spanOfRow1 = 0.0f;
  CHECK(!readLoadingArt(imageOf(flat), info).ok());   // a span that is not a divisor
  Variant falling;
  falling.keyOfRow2 = 8.0f;
  CHECK(!readLoadingArt(imageOf(falling), info).ok());   // keys that do not rise
  Variant loose;
  loose.scaleBase = std::numeric_limits<float>::infinity();
  CHECK(!readLoadingArt(imageOf(loose), info).ok());

  if (g_failures == 0) std::printf("assets_loading_art_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
