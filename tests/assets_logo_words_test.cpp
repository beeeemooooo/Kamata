// The logo's constants as the executable holds them (src/assets/logo_words.h) over made-up data: four floats below the global pointer and a table of five (x, y) pairs. No byte of the game is in it;
// the real values are read by the disc test (ui_logo_disc). What is protected: each word is read from the place the release row names, and a word the image lacks, a non-finite float, an expansion
// that is not positive and letters on different rows are refused.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include "assets/logo_words.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kGlobalPointer = kProgram + 0x80, kTable = kProgram + 0xC0;

ReleaseInfo release() {
  ReleaseInfo info;
  info.loader.globalPointer = kGlobalPointer;
  info.logo = {.entry = 1, .anchorY = 8, .expansion = 12, .partStartAngle = 16, .partSweepAngle = 20, .letterTable = kTable};
  return info;
}

ExecutableImage imageOf(float anchor, float expansion, float start, float sweep, int lastRow = 201, std::uint32_t size = 0x100) {
  std::vector<std::uint8_t> bytes(size, 0);
  const auto put = [&](std::uint32_t below, float value) {
    if (kGlobalPointer - below + 4 <= kProgram + size) load_test::put(bytes, kGlobalPointer - below - kProgram, std::bit_cast<std::uint32_t>(value), 4);
  };
  put(8, anchor);
  put(12, expansion);
  put(16, start);
  put(20, sweep);
  const std::uint16_t xs[5] = {197, 238, 289, 338, 382};
  for (std::uint32_t i = 0; i < 5; ++i) {
    if (kTable - kProgram + 4 * i + 4 > size) break;
    load_test::put(bytes, kTable - kProgram + 4 * i, xs[i], 2);
    load_test::put(bytes, kTable - kProgram + 4 * i + 2, i == 4 ? static_cast<std::uint32_t>(lastRow) : 201u, 2);
  }
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

// The words of the model's scene: four floats below the global pointer, as the release row names them (a word that does not fit in the image is left out: the test of a word the image lacks).
ExecutableImage sceneImage(float focal, float yScale, std::uint32_t size = 0x100) {
  std::vector<std::uint8_t> bytes(size, 0);
  const auto put = [&](std::uint32_t below, float value) {
    if (kGlobalPointer - below + 4 <= kProgram + size) load_test::put(bytes, kGlobalPointer - below - kProgram, std::bit_cast<std::uint32_t>(value), 4);
  };
  put(24, focal);
  put(28, yScale);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void sceneWords() {
  ReleaseInfo info = release();
  info.logo.cameraFocal = 24, info.logo.cameraYScale = 28;
  const auto good = readLogoSceneWords(sceneImage(554.0f, 0.46f), info);
  CHECK(good.ok());
  if (good.ok()) CHECK(good.value.focal == 554.0f && good.value.yScale == 0.46f);
  CHECK(!readLogoSceneWords(sceneImage(std::numeric_limits<float>::infinity(), 0.46f), info).ok());
  CHECK(!readLogoSceneWords(sceneImage(554.0f, 0.0f), info).ok());
  CHECK(!readLogoSceneWords(sceneImage(-1.0f, 0.46f), info).ok());
  CHECK(!readLogoSceneWords(sceneImage(554.0f, 0.46f, 0x60), info).ok());   // the words are not in the image
}

int main() {
  sceneWords();
  const ReleaseInfo info = release();
  const auto good = readLogoWords(imageOf(32736.0f, 1.4f, -0.785f, -1.571f), info);
  CHECK(good.ok());
  if (good.ok()) {
    CHECK(good.value.anchorY == 32736.0f && good.value.expansion == 1.4f && good.value.partStartAngle == -0.785f && good.value.partSweepAngle == -1.571f);
    CHECK(good.value.letterX[0] == 197 && good.value.letterX[4] == 382 && good.value.letterY == 201);
  }
  const float nan = std::numeric_limits<float>::quiet_NaN();
  CHECK(!readLogoWords(imageOf(nan, 1.4f, -0.785f, -1.571f), info).ok());
  CHECK(!readLogoWords(imageOf(32736.0f, 0.0f, -0.785f, -1.571f), info).ok());
  CHECK(!readLogoWords(imageOf(32736.0f, 1.4f, -0.785f, -1.571f, 200), info).ok());
  CHECK(!readLogoWords(imageOf(32736.0f, 1.4f, -0.785f, -1.571f, 201, 0xB0), info).ok());   // the table is not in the image
  if (g_failures == 0) std::printf("assets_logo_words_unit: ok\n");
  return g_failures == 0 ? 0 : 1;
}
