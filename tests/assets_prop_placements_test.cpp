// The props' placements as the executable holds them (src/assets/prop_placements.h) over made-up data: a table of one pointer for each group to a list of record numbers ended by -1, and the
// records. No byte of the game is in it; the real tables are read by every race load, and the picture test compares the props' places against the oracle's frames.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/prop_placements.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000;
constexpr std::uint32_t kLists = kProgram, kRecords = kProgram + 0x100, kGroupOne = kProgram + 0x40, kGroupTwo = kProgram + 0x60;

void putFloat(std::vector<std::uint8_t>& bytes, std::size_t at, float value) { load_test::put(bytes, at, std::bit_cast<std::uint32_t>(value), 4); }

ReleaseInfo release() {
  ReleaseInfo info;
  info.props = {kLists, 2, kRecords, 0x14};
  return info;
}

ExecutableImage makeImage(bool terminated) {
  std::vector<std::uint8_t> bytes(0x400, 0);
  load_test::put(bytes, 0, kGroupOne, 4);   // group 0: records 2, 0
  load_test::put(bytes, 4, kGroupTwo, 4);   // group 1: no record
  load_test::put(bytes, kGroupOne - kProgram, 2, 2);
  load_test::put(bytes, kGroupOne - kProgram + 2, 0, 2);
  load_test::put(bytes, kGroupOne - kProgram + 4, 0xFFFF, 2);
  load_test::put(bytes, kGroupTwo - kProgram, terminated ? 0xFFFF : 0x0001, 2);
  const auto record = [&](std::size_t n, std::uint32_t kind, float yaw, float x, float y, float z) {
    const std::size_t at = kRecords - kProgram + 0x14 * n;
    load_test::put(bytes, at, kind, 4);
    putFloat(bytes, at + 4, yaw);
    putFloat(bytes, at + 8, x);
    putFloat(bytes, at + 12, y);
    putFloat(bytes, at + 16, z);
  };
  record(0, 7, 1.5f, 10.0f, -20.0f, 30.0f);
  record(1, 1, 0.0f, 0.0f, 0.0f, 0.0f);
  record(2, 0xC, -2.5f, 1124.0f, -42.5f, -9132.0f);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

}  // namespace

int main() {
  const ExecutableImage image = makeImage(true);
  const ReleaseInfo info = release();

  // The list's order is the draw's order, and a record is its kind, its yaw and its place.
  const auto first = readPropPlacements(image, info, 0);
  CHECK(first.ok());
  if (first.ok()) {
    CHECK(first.value.size() == 2);
    CHECK(first.value[0].kind == 0xC && first.value[0].yaw == -2.5f && first.value[0].position[0] == 1124.0f && first.value[0].position[1] == -42.5f && first.value[0].position[2] == -9132.0f);
    CHECK(first.value[1].kind == 7 && first.value[1].yaw == 1.5f && first.value[1].position[2] == 30.0f);
  }
  const auto empty = readPropPlacements(image, info, 1);
  CHECK(empty.ok() && empty.value.empty());

  // A group the table lacks is refused, and so is a list that runs out of the file's bytes without its -1 (the executable's data is not read past what the file holds).
  CHECK(!readPropPlacements(image, info, 2).ok());
  const ExecutableImage open = makeImage(false);
  CHECK(!readPropPlacements(open, info, 1).ok());

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("prop placements: ok\n");
  return 0;
}
