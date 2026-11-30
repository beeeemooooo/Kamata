// The title's words as the executable holds them (src/assets/title_words.h) over made-up data: a table of four sprites of three 64-bit words and four 16-bit delays. No byte of the game is in it; the real
// values are the disc test's. What is protected: each word is read from the place the release row names, and a table the image lacks and delays that do not grow are refused.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/title_words.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kTable = kProgram + 0x40, kDelays = kProgram + 0xC0;

ReleaseInfo release() {
  ReleaseInfo info;
  info.title = {.spriteTable = kTable, .spriteDelay = kDelays};
  return info;
}

ExecutableImage imageOf(const std::int16_t (&delays)[4], std::uint32_t size = 0x100) {
  std::vector<std::uint8_t> bytes(size, 0);
  for (std::uint32_t i = 0; i < 12; ++i) {
    if (kTable - kProgram + 8 * i + 8 > size) break;
    load_test::put(bytes, kTable - kProgram + 8 * i, 0x11110000u + i, 4);
    load_test::put(bytes, kTable - kProgram + 8 * i + 4, 0x22220000u + i, 4);
  }
  for (std::uint32_t i = 0; i < 4; ++i) {
    if (kDelays - kProgram + 2 * i + 2 > size) break;
    load_test::put(bytes, kDelays - kProgram + 2 * i, static_cast<std::uint16_t>(delays[i]), 2);
  }
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

int main() {
  const ReleaseInfo info = release();
  const std::int16_t good[4] = {180, 210, 240, 300};
  const auto words = readTitleWords(imageOf(good), info);
  CHECK(words.ok());
  if (words.ok()) {
    CHECK(words.value.spriteTable[0] == 0x2222000011110000ull && words.value.spriteTable[11] == 0x2222000B1111000Bull);
    CHECK(words.value.spriteDelay[0] == 180 && words.value.spriteDelay[3] == 300);
  }
  const std::int16_t flat[4] = {180, 210, 205, 300};
  CHECK(!readTitleWords(imageOf(flat), info).ok());
  const std::int16_t negative[4] = {-1, 210, 240, 300};
  CHECK(!readTitleWords(imageOf(negative), info).ok());
  CHECK(!readTitleWords(imageOf(good, 0x80), info).ok());   // the image ends before the delays
  if (g_failures == 0) std::printf("assets_title_words_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
