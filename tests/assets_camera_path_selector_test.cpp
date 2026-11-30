// The camera-path selector (src/assets/camera_path_selector.h) over a made-up table: the index the game's loader computes, its clamps, and the refusals. No byte of the game is in it; the real table
// is read by the disc test of the survey (`kamatatool camera-path-survey`).
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/camera_path_selector.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kTable = kProgram + 0x40;

ReleaseInfo release() {
  ReleaseInfo info;
  info.cameraPath = {.selectorTable = kTable, .groups = 3, .subsPerGroup = 2, .firstEntry = 100, .entryCount = 12};
  return info;
}

// Word i of the table is 100 + i: every cell tells its own place.
ExecutableImage makeImage(std::uint32_t words, std::uint32_t firstWord = 100) {
  std::vector<std::uint8_t> bytes(0x200, 0);
  for (std::uint32_t i = 0; i < words; ++i) load_test::put(bytes, kTable - kProgram + 4 * i, firstWord + i, 4);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

int main() {
  const ReleaseInfo info = release();
  const ExecutableImage image = makeImage(12);

  const auto read = readCameraPathSelector(image, info);
  CHECK(read.ok());
  if (!read.ok()) return 1;
  const CameraPathSelector& selector = read.value;
  CHECK(selector.words.size() == 12 && selector.words[0] == 100 && selector.words[11] == 111 && selector.groups == 3 && selector.subsPerGroup == 2);

  // The index is (group * subs + sub), plus the table's half of the other direction.
  CHECK(selector.entryOf(0, 0, 0) == 100);
  CHECK(selector.entryOf(2, 1, 0) == 105);
  CHECK(selector.entryOf(1, 1, 0) == 103);
  CHECK(selector.entryOf(0, 0, 1) == 106);
  CHECK(selector.entryOf(2, 1, 1) == 111);
  CHECK(selector.entryOf(1, 0, 7) == 108);   // any direction but 0 is the second half

  // A group or sub past the table is read as 0, a negative one too (the game compares unsigned); the other of the pair stays.
  CHECK(selector.entryOf(3, 1, 0) == 101);
  CHECK(selector.entryOf(-1, 1, 0) == 101);
  CHECK(selector.entryOf(2, 2, 0) == 104);
  CHECK(selector.entryOf(2, -5, 1) == 110);

  // A word outside the camera-path entries, below or above, a table the file does not hold and a release row with no table are refused.
  CHECK(!readCameraPathSelector(makeImage(12, 99), info).ok());
  CHECK(!readCameraPathSelector(makeImage(12, 101), info).ok());
  ReleaseInfo wide = info;
  wide.cameraPath.selectorTable = kProgram + 0x1F8;   // the 12 words run past the segment
  CHECK(!readCameraPathSelector(image, wide).ok());
  CHECK(!readCameraPathSelector(image, ReleaseInfo{}).ok());

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("camera-path selector: ok\n");
  return 0;
}
