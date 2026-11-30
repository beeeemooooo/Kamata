// `load::loadLightData` and `load::lightEntryOf` (src/load/light_data_load.h) over a light file and an executable made here: the tables are sliced by the offsets, the load's fix-up
// (negated, normalised, transposed directions) is made, a direction of zero length stays zero, the tint scale is the executable's, and the refusals. No disc; the disc's own light
// file is checked by `select_lockstep` (the tint of every car and the last car's matrices against the oracle).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "check.h"
#include "load/light_data_load.h"
#include "load_test_support.h"

int g_failures = 0;

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;

constexpr std::uint32_t kTintScale = 0x2F57D0, kLightTable = 0x2F57B0;

void put32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) { std::memcpy(out.data() + at, &value, 4); }

void putFloat(std::vector<std::uint8_t>& out, std::size_t at, float value) { std::memcpy(out.data() + at, &value, 4); }

// The executable: the byte table of light entries from 0x2F57B0 and the tint scale at 0x2F57D0 (its segment starts at the table).
assets::ExecutableImage executable() {
  std::vector<std::uint8_t> bytes(0x30, 0);
  for (std::size_t i = 0; i < 21; ++i) bytes[i] = static_cast<std::uint8_t>(i < 5 ? i : i - 2);
  const float scale[4] = {128.0f, 128.0f, 128.0f, 1.0f};
  for (std::size_t i = 0; i < 4; ++i) putFloat(bytes, (kTintScale - kLightTable) + 4 * i, scale[i]);
  auto image = assets::ExecutableImage::parse(kamata::load_test::makeElf({{kLightTable, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

// A light file: a bundle of one block at 0x10 holding two records, run tables of 2 and 4 bytes, and five station tables of 3 bytes.
std::vector<std::uint8_t> lightFile() {
  const std::size_t block = 0x10, directions = 0x30, colours = directions + 128, runsA = colours + 128, runsB = runsA + 2, stations = runsB + 4;
  std::vector<std::uint8_t> file(block + stations + 15, 0);
  put32(file, 0, 1);
  put32(file, 4, static_cast<std::uint32_t>(block));
  put32(file, block, 2);
  const std::size_t offsets[9] = {directions, colours, runsA, runsB, stations, stations + 3, stations + 6, stations + 9, stations + 12};
  for (std::size_t i = 0; i < 9; ++i) put32(file, block + 4 + 4 * i, static_cast<std::uint32_t>(offsets[i]));
  // Record 0: rows (0, 0, 2), (0, 3, 0), a zero row, and (1, 2, 3, 4). Record 1: all zero.
  putFloat(file, block + directions + 8, 2.0f);
  putFloat(file, block + directions + 16 + 4, 3.0f);
  for (std::size_t lane = 0; lane < 4; ++lane) putFloat(file, block + directions + 48 + 4 * lane, static_cast<float>(lane + 1));
  putFloat(file, block + colours + 4, 0.5f);
  file[block + runsA] = 1;
  file[block + runsA + 1] = 5;
  const std::uint8_t pairsB[4] = {0, 2, 1, 3};   // record 0 for two nodes, record 1 for three: five in all, as the first table
  for (std::size_t i = 0; i < 4; ++i) file[block + runsB + i] = pairsB[i];
  for (std::size_t i = 0; i < 15; ++i) file[block + stations + i] = static_cast<std::uint8_t>(0x10 + i);
  return file;
}

void testLoad() {
  const auto image = executable();
  const std::vector<std::uint8_t> file = lightFile();
  const auto light = load::loadLightData(file, image, assets::knownReleases()[0].light);
  CHECK(light.ok());
  CHECK(light.value.directions.size() == 2 && light.value.colours.size() == 2);
  // Rows 0 to 2 negated and normalised (the zero row stays zero, w zero), then the matrix transposed.
  const kamata::core::Mat4& d = light.value.directions[0];
  CHECK(d.row[0].x == 0.0f && d.row[0].y == 0.0f && d.row[0].z == 0.0f && d.row[0].w == 1.0f);
  CHECK(d.row[1].x == 0.0f && d.row[1].y == -1.0f && d.row[1].z == 0.0f && d.row[1].w == 2.0f);
  CHECK(d.row[2].x == -1.0f && d.row[2].y == 0.0f && d.row[2].z == 0.0f && d.row[2].w == 3.0f);
  CHECK(d.row[3].x == 0.0f && d.row[3].w == 4.0f);
  CHECK(light.value.colours[0].row[0].y == 0.5f);   // the colours are as the file has them
  CHECK(light.value.runsA.size() == 2 && light.value.runsA[1] == 5 && light.value.runsB.size() == 4 && light.value.runsB[3] == 3);
  CHECK(light.value.stations[0].size() == 3 && light.value.stations[0][0] == 0x10 && light.value.stations[4].size() == 3 && light.value.stations[4][2] == 0x1E);
  CHECK(light.value.tintScale.x == 128.0f && light.value.tintScale.w == 1.0f);
  CHECK(light.value.nodeCount == 5);
}

void testRefusals() {
  const auto image = executable();
  const std::vector<std::uint8_t> good = lightFile();
  CHECK(!load::loadLightData(std::vector<std::uint8_t>(4, 0), image, assets::knownReleases()[0].light).ok());                       // shorter than a bundle's header
  std::vector<std::uint8_t> noBlock = good;
  put32(noBlock, 0, 0);
  CHECK(!load::loadLightData(noBlock, image, assets::knownReleases()[0].light).ok());
  std::vector<std::uint8_t> outOfOrder = good;
  put32(outOfOrder, 0x10 + 4 + 4 * 2, 0x400);                                                     // the colours' table past the next
  CHECK(!load::loadLightData(outOfOrder, image, assets::knownReleases()[0].light).ok());
  std::vector<std::uint8_t> tooMany = good;
  put32(tooMany, 0x10, 99);                                                                       // more records than the tables hold
  CHECK(!load::loadLightData(tooMany, image, assets::knownReleases()[0].light).ok());
  std::vector<std::uint8_t> unevenRuns = good;
  unevenRuns[0x10 + 0x30 + 256 + 2 + 3] = 1;                                                      // the second table now covers four nodes, the first five
  CHECK(!load::loadLightData(unevenRuns, image, assets::knownReleases()[0].light).ok());
  std::vector<std::uint8_t> missingRecord = good;
  missingRecord[0x10 + 0x30 + 256 + 2] = 2;                                                       // a run names record 2 of 2
  CHECK(!load::loadLightData(missingRecord, image, assets::knownReleases()[0].light).ok());
  std::vector<std::uint8_t> shortStations = good;
  put32(shortStations, 0x10 + 4 + 4 * 5, 0x30 + 256 + 2 + 4 + 1);                                 // the first station table has two bytes: fewer nibbles than nodes
  CHECK(!load::loadLightData(shortStations, image, assets::knownReleases()[0].light).ok());
  const std::vector<std::uint8_t> truncated(good.begin(), good.begin() + 0x20);
  CHECK(!load::loadLightData(truncated, image, assets::knownReleases()[0].light).ok());
}

void testEntry() {
  const auto image = executable();
  const assets::ReleaseInfo& release = assets::knownReleases()[0];
  const auto entry = load::lightEntryOf(release, image, 6);   // the byte table holds 0 1 2 3 4 3 4 5 ...: key 6 reads the seventh byte
  CHECK(entry.ok() && entry.value == release.light.courseFirstEntry + 4);
  CHECK(!load::lightEntryOf(release, image, 400).ok());       // a key past the bytes the file holds
}

}  // namespace

int main() {
  testLoad();
  testRefusals();
  testEntry();
  if (g_failures == 0) std::printf("light data loader tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
