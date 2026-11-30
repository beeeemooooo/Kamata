// The hinges of the cars' extra pieces over a made-up executable (src/assets/car_extra_hinges.h, docs/behaviour/car-draw-passes.md 10): seven distinct points and four distinct angles, so a row that took another
// row's point, piece, turn or angle is seen; and the refusals. No byte of the game is in it.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "assets/car_extra_hinges.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kHingeTable = kProgram + 0x100, kAngleTable = kProgram + 0x200;

void putFloat(std::vector<std::uint8_t>& bytes, std::size_t at, float value) {
  std::uint32_t word = 0;
  std::memcpy(&word, &value, 4);
  load_test::put(bytes, at, word, 4);
}

// Point `row` is (x, 10 + row, 100 + row) with x mirrored in the two lamp pairs; the angles are -0.25, 0.25, 1.5 and 0.5.
std::vector<std::uint8_t> tableBytes() {
  std::vector<std::uint8_t> bytes(0x400, 0);
  const std::array<float, 7> x{-9.0f, 9.0f, -8.0f, 8.0f, 0.0f, 1.0f, 2.0f};
  const std::array<float, 7> y{10.0f, 10.0f, 12.0f, 12.0f, 14.0f, 15.0f, 16.0f}, z{100.0f, 100.0f, 102.0f, 102.0f, 104.0f, 105.0f, 106.0f};
  for (std::size_t row = 0; row < 7; ++row) {
    const std::size_t at = kHingeTable - kProgram + 0x10 * row;
    putFloat(bytes, at, x[row]);
    putFloat(bytes, at + 4, y[row]);
    putFloat(bytes, at + 8, z[row]);
    putFloat(bytes, at + 12, 1.0f);
  }
  const std::array<float, 4> angles{-0.25f, 0.25f, 1.5f, 0.5f};
  for (std::size_t i = 0; i < 4; ++i) putFloat(bytes, kAngleTable - kProgram + 4 * i, angles[i]);
  return bytes;
}

core::Outcome<CarExtraHinges> readFrom(const std::vector<std::uint8_t>& bytes) {
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  ReleaseInfo release;
  release.carExtra = {kHingeTable, kAngleTable};
  return readCarExtraHinges(image.value, release);
}

void everyRowIsItsOwn() {
  const auto read = readFrom(tableBytes());
  CHECK(read.ok());
  if (!read.ok()) return;
  struct Want {
    std::int32_t model;
    std::uint8_t piece;
    CarExtraTurn turn;
    std::array<float, 3> hinge;
    bool hasFixedTurn;
    float fixedTurn;
  };
  const std::array<Want, 7> want{{
      {4, 0, CarExtraTurn::Lamp, {-9.0f, 10.0f, 100.0f}, true, -0.25f}, {4, 1, CarExtraTurn::Lamp, {9.0f, 10.0f, 100.0f}, true, 0.25f},
      {5, 0, CarExtraTurn::Lamp, {-8.0f, 12.0f, 102.0f}, true, -0.25f}, {5, 1, CarExtraTurn::Lamp, {8.0f, 12.0f, 102.0f}, true, 0.25f},
      {8, 0, CarExtraTurn::Lamp, {0.0f, 14.0f, 104.0f}, false, 0.0f},
      {16, 0, CarExtraTurn::Steering, {1.0f, 15.0f, 105.0f}, true, 1.5f}, {17, 0, CarExtraTurn::Steering, {2.0f, 16.0f, 106.0f}, true, 0.5f},
  }};
  for (std::size_t row = 0; row < want.size(); ++row) {
    const CarExtraHinge& got = read.value[row];
    CHECK(got.model == want[row].model && got.piece == want[row].piece && got.turn == want[row].turn);
    CHECK(got.hinge == want[row].hinge);
    CHECK(got.hasFixedTurn == want[row].hasFixedTurn && got.fixedTurn == want[row].fixedTurn);
  }
  // The models' piece counts are the rows': two for 4 and 5, one for 8, 16 and 17, none for any other.
  CHECK(carExtraHingeCount(4) == 2 && carExtraHingeCount(5) == 2 && carExtraHingeCount(8) == 1 && carExtraHingeCount(16) == 1 && carExtraHingeCount(17) == 1);
  CHECK(carExtraHingeCount(0) == 0 && carExtraHingeCount(6) == 0 && carExtraHingeCount(9) == 0);
}

void aTableThatIsNotTheHingesIsRefused() {
  std::vector<std::uint8_t> notMirrored = tableBytes();
  putFloat(notMirrored, kHingeTable - kProgram + 0x10, 9.5f);   // model 4's second hinge is no longer the first's mirror image
  CHECK(!readFrom(notMirrored).ok());
  std::vector<std::uint8_t> sameTurns = tableBytes();
  putFloat(sameTurns, kAngleTable - kProgram + 4, -0.25f);      // the two lamps' turns are no longer opposite
  CHECK(!readFrom(sameTurns).ok());
  std::vector<std::uint8_t> notFinite = tableBytes();
  putFloat(notFinite, kHingeTable - kProgram + 0x10 * 5 + 8, std::numeric_limits<float>::infinity());
  CHECK(!readFrom(notFinite).ok());
  // A table outside the executable's image is an error of the read, not zeros.
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, tableBytes()}}));
  CHECK(image.ok());
  ReleaseInfo release;
  release.carExtra = {kProgram + 0x10000, kAngleTable};
  CHECK(!readCarExtraHinges(image.value, release).ok());
}

}  // namespace

int main() {
  everyRowIsItsOwn();
  aTableThatIsNotTheHingesIsRefused();
  if (g_failures == 0) std::printf("assets_car_extra_hinges: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
