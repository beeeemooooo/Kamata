// `load::loadFogData` (src/load/fog_data_load.h) over an executable made here: the jump table of 0x21EA38 is decoded from its stubs (a constant, zero, minus one for no row), the row's two
// distance words and the keyframes with the record before the table are read, and each refusal is made by name. No disc; the disc's own table is checked by `select_lockstep` (the colour and
// the distances of every tick against the oracle).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "check.h"
#include "load/fog_data_load.h"
#include "load_test_support.h"

int g_failures = 0;

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;

constexpr std::uint32_t kMap = 0x1000, kStubs = 0x1100, kRows = 0x1200, kPointers = 0x1400, kKeyframes = 0x1500, kStride = 0x40;

assets::FogRelease release() { return {.courseMap = kMap, .courseKeys = 4, .rows = kRows, .rowStride = 0x24, .rowCount = 2, .keyframeTable = kPointers, .keyframeStride = kStride}; }

void put32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) { kamata::load_test::put(out, at, value, 4); }

void putFloat(std::vector<std::uint8_t>& out, std::size_t at, float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, 4);
  put32(out, at, bits);
}

struct Tables {
  std::vector<std::uint8_t> map = std::vector<std::uint8_t>(16, 0);
  std::vector<std::uint8_t> stubs = std::vector<std::uint8_t>(0x40, 0);
  std::vector<std::uint8_t> rows = std::vector<std::uint8_t>(0x24 * 2, 0);
  std::vector<std::uint8_t> pointers = std::vector<std::uint8_t>(8, 0);
  std::vector<std::uint8_t> keyframes = std::vector<std::uint8_t>(0x400, 0);
};

// Four keys: 0 maps to row 1 by `addiu v0, zero, 1`, 1 to row 0 by `daddu v0, zero, zero`, 2 to no row (-1), 3 to a stub that is not a constant return. Row 1's keyframes are
// a sentinel (key 900) and keys 500, 200 and 0, whose colours differ in their first lane (10, 20, 30); row 0 has a key that does not fall.
Tables made() {
  Tables t;
  const std::uint32_t stub[4] = {kStubs, kStubs + 8, kStubs + 16, kStubs + 24};
  for (std::size_t i = 0; i < 4; ++i) put32(t.map, 4 * i, stub[i]);
  put32(t.stubs, 0, 0x03E00008u), put32(t.stubs, 4, 0x24020001u);
  put32(t.stubs, 8, 0x03E00008u), put32(t.stubs, 12, 0x0000102Du);
  put32(t.stubs, 16, 0x03E00008u), put32(t.stubs, 20, 0x2402FFFFu);
  put32(t.stubs, 24, 0x03E00008u), put32(t.stubs, 28, 0x0000000Fu);   // jr ra, then something that is not `v0 = constant`
  put32(t.rows, 0x24 + 0x0C, 600), put32(t.rows, 0x24 + 0x10, 12000);
  put32(t.rows, 0x0C, 800), put32(t.rows, 0x10, 5000);
  put32(t.pointers, 0, kKeyframes + 4 * kStride), put32(t.pointers, 4, kKeyframes + 0 * kStride + kStride);   // row 0 at record 4 (a key that rises), row 1 at record 1 (record 0 is its sentinel)
  const std::uint32_t keys[5] = {900, 500, 200, 0, 0};
  for (std::size_t i = 0; i < 4; ++i) {
    put32(t.keyframes, kStride * i, keys[i]);
    putFloat(t.keyframes, kStride * i + 0x10, 10.0f * static_cast<float>(i));
    putFloat(t.keyframes, kStride * i + 0x14, 100.0f);
  }
  put32(t.keyframes, kStride * 3, 0);
  put32(t.keyframes, kStride * 4, 5000), put32(t.keyframes, kStride * 5, 6000);   // row 0: a record before the table with key 0, then keys that rise
  return t;
}

assets::ExecutableImage image(const Tables& t) {
  auto parsed = assets::ExecutableImage::parse(kamata::load_test::makeElf({{kMap, t.map}, {kStubs, t.stubs}, {kRows, t.rows}, {kPointers, t.pointers}, {kKeyframes, t.keyframes}}));
  CHECK(parsed.ok());
  return std::move(parsed.value);
}

void testLoad() {
  const Tables t = made();
  const auto fog = load::loadFogData(image(t), release(), 0);
  CHECK(fog.ok());
  CHECK(fog.value.nearWord == 600 && fog.value.farWord == 12000);
  CHECK(fog.value.keys.size() == 4);   // the sentinel and three keyframes, the last at key 0
  CHECK(fog.value.keys[0].key == 900 && fog.value.keys[1].key == 500 && fog.value.keys[3].key == 0);
  CHECK(fog.value.keys[1].colour.x == 10.0f && fog.value.keys[2].colour.x == 20.0f && fog.value.keys[1].colour.y == 100.0f);   // the column of the one-player view
}

void testRefusals() {
  Tables t = made();
  CHECK(!load::loadFogData(image(t), release(), 4).ok());   // past the jump table
  CHECK(!load::loadFogData(image(t), release(), 2).ok());   // the original maps it to -1
  CHECK(!load::loadFogData(image(t), release(), 3).ok());   // a stub that is not a constant return
  CHECK(!load::loadFogData(image(t), release(), 1).ok());   // row 0's keys rise
  Tables noSentinel = made();
  put32(noSentinel.keyframes, 0, 100);                      // the sentinel is not above the first key
  CHECK(!load::loadFogData(image(noSentinel), release(), 0).ok());
  Tables noEnd = made();
  put32(noEnd.keyframes, kStride * 3, 7);                   // the last key is above 0 and the table runs on to keys that are not 0
  put32(noEnd.keyframes, kStride * 4, 5);
  CHECK(!load::loadFogData(image(noEnd), release(), 0).ok());
  assets::FogRelease smaller = release();
  smaller.rowCount = 1;
  CHECK(!load::loadFogData(image(t), smaller, 0).ok());     // row 1 is past the table's rows
}

}  // namespace

int main() {
  testLoad();
  testRefusals();
  if (g_failures == 0) std::printf("fog data loader tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
