// The VS car page's camera rows over a made-up executable (src/assets/vs_camera_rows.h): every row is its own (distinct words), a car's row finds its camera row (the rows past the table's own share its last), and the refusals (a row past the image, a word that
// is not finite). No byte of the game is in it.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "assets/vs_camera_rows.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kRows = kProgram + 0x100, kCount = 3;

void putFloat(std::vector<std::uint8_t>& bytes, std::size_t at, float value) {
  std::uint32_t word = 0;
  std::memcpy(&word, &value, 4);
  load_test::put(bytes, at, word, 4);
}

// Row i: the angles (i + 0.25, i + 0.5, i + 0.75) and the eye (10 i, 20 i, 30 i).
std::vector<std::uint8_t> tableBytes() {
  std::vector<std::uint8_t> bytes(0x400, 0);
  for (std::size_t i = 0; i < kCount; ++i) {
    const std::size_t at = kRows - kProgram + 0x20 * i;
    const float f = static_cast<float>(i);
    putFloat(bytes, at, f + 0.25f);
    putFloat(bytes, at + 4, f + 0.5f);
    putFloat(bytes, at + 8, f + 0.75f);
    putFloat(bytes, at + 0x10, 10.0f * f);
    putFloat(bytes, at + 0x14, 20.0f * f);
    putFloat(bytes, at + 0x18, 30.0f * f);
  }
  return bytes;
}

core::Outcome<std::vector<VsCameraRow>> readFrom(const std::vector<std::uint8_t>& bytes, std::uint32_t count) {
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  MenuSceneRelease scene;
  scene.vsCameraRows = kRows;
  scene.vsCameraRowCount = count;
  return readVsCameraRows(image.value, scene);
}

}  // namespace

int main() {
  const auto read = readFrom(tableBytes(), kCount);
  CHECK(read.ok());
  if (read.ok()) {
    CHECK(read.value.size() == kCount);
    for (std::uint32_t i = 0; i < kCount; ++i) {
      const VsCameraRow* row = vsCameraRowOfCar(read.value, i);
      const float f = static_cast<float>(i);
      CHECK(row != nullptr && row->address == kRows + 0x20 * i && row->pitch == f + 0.25f && row->yaw == f + 0.5f && row->roll == f + 0.75f && row->eye[0] == 10.0f * f && row->eye[1] == 20.0f * f &&
            row->eye[2] == 30.0f * f);
    }
    CHECK(vsCameraRowOfCar(read.value, kCount + 3) == &read.value.back());   // the rows past the table's own share its last
  }
  CHECK(vsCameraRowOfCar({}, 0) == nullptr);   // no table
  CHECK(!readFrom(tableBytes(), 100).ok());   // a table that runs past the image
  std::vector<std::uint8_t> bad = tableBytes();
  putFloat(bad, kRows - kProgram + 0x20 + 4, std::numeric_limits<float>::infinity());
  CHECK(!readFrom(bad, kCount).ok());
  if (g_failures == 0) std::puts("ok");
  return g_failures == 0 ? 0 : 1;
}
