// The effects' constants as the executable holds them (src/assets/effect_words.h) over made-up data: six floats below the global pointer. No byte of the game is in it; the real words are read by every
// race load. What is protected: each word is read from the place the release row names, and a word the image lacks, a non-finite one, a divisor or a focal length that is not positive is refused.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include "assets/effect_words.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kGlobalPointer = kProgram + 0x80;

// Six words at 8, 12, 16, 20, 24 and 28 bytes below the global pointer, in the order of `EffectsRelease`.
ReleaseInfo release() {
  ReleaseInfo info;
  info.loader.globalPointer = kGlobalPointer;
  info.effects = {.sparkSidewaysDivisor = 8, .sparkVerticalDivisor = 12, .sparkVerticalOffset = 16, .sparkGravity = 20, .sparkVelocityFloor = 24, .referenceFocal = 28};
  return info;
}

ExecutableImage imageOf(float sideways, float vertical, float offset, float gravity, float floor, float focal, std::uint32_t size = 0x100) {
  std::vector<std::uint8_t> bytes(size, 0);
  const auto put = [&](std::uint32_t below, float value) {
    if (kGlobalPointer - below + 4 <= kProgram + size) load_test::put(bytes, kGlobalPointer - below - kProgram, std::bit_cast<std::uint32_t>(value), 4);
  };
  put(8, sideways);
  put(12, vertical);
  put(16, offset);
  put(20, gravity);
  put(24, floor);
  put(28, focal);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

int main() {
  const ReleaseInfo info = release();
  const auto good = readEffectWords(imageOf(65535.0f, 131070.0f, 0.3f, 0.09f, -1.3f, 530.0f), info);
  CHECK(good.ok());
  if (good.ok()) {
    CHECK(good.value.sparkSidewaysDivisor == 65535.0f && good.value.sparkVerticalDivisor == 131070.0f && good.value.sparkVerticalOffset == 0.3f);
    CHECK(good.value.sparkGravity == 0.09f && good.value.sparkVelocityFloor == -1.3f && good.value.referenceFocal == 530.0f);
  }
  const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
  CHECK(!readEffectWords(imageOf(nan, 131070.0f, 0.3f, 0.09f, -1.3f, 530.0f), info).ok());    // not a number
  CHECK(!readEffectWords(imageOf(65535.0f, 131070.0f, 0.3f, inf, -1.3f, 530.0f), info).ok());  // not finite
  CHECK(!readEffectWords(imageOf(0.0f, 131070.0f, 0.3f, 0.09f, -1.3f, 530.0f), info).ok());    // a divisor of zero
  CHECK(!readEffectWords(imageOf(65535.0f, -1.0f, 0.3f, 0.09f, -1.3f, 530.0f), info).ok());    // a negative divisor
  CHECK(!readEffectWords(imageOf(65535.0f, 131070.0f, 0.3f, 0.09f, -1.3f, 0.0f), info).ok());  // a focal length of zero
  CHECK(!readEffectWords(imageOf(65535.0f, 131070.0f, 0.3f, 0.09f, -1.3f, 530.0f, 0x78), info).ok());   // the image ends before the word 8 bytes below the pointer
  if (g_failures != 0) {
    std::printf("assets_effect_words_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("assets_effect_words_unit: ok\n");
  return 0;
}
