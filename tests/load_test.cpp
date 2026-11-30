// The loader's executable image and the tables it reads from it, over executables made here (docs/formats/EXECUTABLE.md). No disc.
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <cstring>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/release.h"
#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "core/float_bits.h"
#include "load/car_body_load.h"
#include "load/data_tables_load.h"
#include "load/decibel_levels.h"
#include "load/car_model_load.h"
#include "assets/executable_image.h"
#include "load/grid_order.h"
#include "load/game_constants_load.h"
#include "load/race_data_load.h"
#include "load/car_sound_load.h"
#include "load/car_sound_records.h"
#include "load/engine_bank_load.h"
#include "load/sound_load.h"
#include "load/sound_levels_load.h"
#include "load/sound_ranges_load.h"
#include "sim/sound_state.h"
#include "load/race_selection.h"
#include "load/race_tables_load.h"
#include "load/specification_load.h"
#include "load_test_support.h"
#include "sim/car_physics.h"

int g_failures = 0;

namespace {

const kamata::assets::EntryNumbers& kEntries = kamata::assets::knownReleases()[0].entries;

namespace load = kamata::load;
namespace assets = kamata::assets;
namespace sim = kamata::sim;
namespace core = kamata::core;
using kamata::core::floatToBits;
using kamata::load_test::makeElf;
using kamata::load_test::put;
using kamata::load_test::SegmentSpec;

// Bytes of words from `first` to `end`, each word the bits of its own address: a read says by its value where it read.
std::vector<std::uint8_t> addressWords(std::uint32_t first, std::uint32_t end) {
  std::vector<std::uint8_t> bytes(end - first);
  for (std::uint32_t a = first; a < end; a += 4) put(bytes, a - first, a, 4);
  return bytes;
}

assets::ExecutableImage parsed(std::vector<std::uint8_t> file) {
  auto image = assets::ExecutableImage::parse(std::move(file));
  CHECK(image.ok());
  return std::move(image.value);
}

void testParseRefusals() {
  const SegmentSpec fine{0x200000, {1, 2, 3, 4, 5, 6, 7, 8}};
  CHECK(assets::ExecutableImage::parse(makeElf({fine})).ok());
  CHECK(!assets::ExecutableImage::parse({}).ok());

  std::vector<std::uint8_t> badMagic = makeElf({fine});
  badMagic[1] = 'X';
  CHECK(assets::ExecutableImage::parse(badMagic).error.find("not an ELF") != std::string::npos);

  CHECK(assets::ExecutableImage::parse(makeElf({fine}, 40)).error.find("not MIPS") != std::string::npos);
  CHECK(!assets::ExecutableImage::parse(makeElf({fine}, 8, 2)).ok());
  CHECK(assets::ExecutableImage::parse(makeElf({})).error.find("no loadable segment") != std::string::npos);
  CHECK(!assets::ExecutableImage::parse(makeElf({{0x200000, {1, 2, 3, 4}, 0, 4}})).ok());  // only a note segment

  std::vector<std::uint8_t> past = makeElf({fine});
  put(past, 52 + 16, 0x1000, 4);  // the segment now claims more bytes than the file has
  put(past, 52 + 20, 0x1000, 4);
  CHECK(assets::ExecutableImage::parse(past).error.find("past the end of the file") != std::string::npos);

  std::vector<std::uint8_t> mapsLess = makeElf({fine});
  put(mapsLess, 52 + 20, 4, 4);  // the file holds 8 bytes of a segment that maps 4
  CHECK(assets::ExecutableImage::parse(mapsLess).error.find("more bytes in the file than it maps") != std::string::npos);

  std::vector<std::uint8_t> sharedObject = makeElf({fine});
  put(sharedObject, 16, 3, 2);
  CHECK(assets::ExecutableImage::parse(sharedObject).error.find("not an executable") != std::string::npos);

  // The segments overlap in memory, though not in the bytes the file holds.
  CHECK(assets::ExecutableImage::parse(makeElf({{0x200000, {1, 2, 3, 4}, 0x100}, {0x200080, {1, 2, 3, 4}}})).error.find("overlap") != std::string::npos);
  CHECK(assets::ExecutableImage::parse(makeElf({fine, {0x200004, {1, 2, 3, 4, 5, 6, 7, 8}}})).error.find("overlap") != std::string::npos);
  CHECK(assets::ExecutableImage::parse(makeElf({{0xFFFFFFFCu, {1, 2, 3, 4, 5, 6, 7, 8}}})).error.find("wraps") != std::string::npos);

  std::vector<std::uint8_t> tableAway = makeElf({fine});
  put(tableAway, 28, 0x100000, 4);
  CHECK(assets::ExecutableImage::parse(tableAway).error.find("program headers") != std::string::npos);
}

void testReads() {
  assets::ExecutableImage image = parsed(makeElf({{0x200000, {0x78, 0x56, 0x34, 0x12, 0x00, 0x00, 0x80, 0x3F, 0xFE, 0xFF}, 0x100000}, {0x400000, {9, 9, 9, 9}}}));
  assets::ImageReader reader(image);
  CHECK(reader.u32(0x200000) == 0x12345678);
  CHECK(reader.u16(0x200000) == 0x5678);
  CHECK(reader.u8(0x200003) == 0x12);
  CHECK(reader.f32(0x200004) == 1.0f);
  CHECK(reader.s32(0x200006) == static_cast<std::int32_t>(0xFFFE3F80));
  CHECK(reader.u32(0x400000) == 0x09090909);
  CHECK(reader.status().ok());
  CHECK(image.bytesAt(0x200000, 10).size() == 10 && image.bytesAt(0x200000, 11).empty() && image.bytesAt(0x200009, 2).empty() && image.bytesAt(0x1FFFFC, 8).empty());
  CHECK(image.bytesAt(0x200001, 2)[0] == 0x56 && image.bytesAt(0x200001, 2)[1] == 0x34);
}

// A read past the file's bytes is a failure that names the address, not a zero (the part of a segment the boot code writes is not in the file);
// the first failure is the one reported and every later read answers zero.
void testRefusedReads() {
  assets::ExecutableImage image = parsed(makeElf({{0x200000, {1, 0, 0, 0, 2, 0, 0, 0}, 0x1000}}));
  {
    assets::ImageReader reader(image);
    CHECK(reader.u32(0x200004) == 2);
    CHECK(reader.u32(0x200100) == 0);  // inside the segment's memory, past the file's bytes
    CHECK(!reader.status().ok());
    CHECK(reader.status().error.find("0x200100") != std::string::npos);
    CHECK(reader.u32(0x200000) == 0);  // after a failure every read is zero, and the failure stays the first
    CHECK(reader.status().error.find("0x200100") != std::string::npos);
  }
  {
    assets::ImageReader reader(image);
    reader.u32(0x200006);  // runs over the end of the bytes
    CHECK(reader.status().error.find("0x200006") != std::string::npos);
  }
  {
    assets::ImageReader reader(image);
    reader.f32(0x100000);  // below every segment
    CHECK(!reader.status().ok());
  }
}

void testReleaseRows() {
  const kamata::assets::ReleaseInfo& us = kamata::assets::knownReleases()[0];
  CHECK(us.loader.globalPointer == 0x33A670 && us.loader.timeStepSourceBelowGlobalPointer == 0x79A0 && us.loader.positionScale == 16.0f);
  CHECK(us.entries.coursePackFirst == 253 && us.entries.courseTablesFirst == 246 && us.entries.courseFlagsFirst == 1089);
  CHECK(us.geometry.courseEntries.size() == 15 && us.geometry.firstCarEntry == 269 && us.geometry.carModels == 18);
}

// The data section of the US release holds words from the surface table (0x2E22D0) to the end of the file's bytes (0x334A64).
constexpr std::uint32_t kDataFirst = 0x2E2000, kDataEnd = 0x334A64;

void testConstantsReadTheirAddresses() {
  assets::ExecutableImage image = parsed(makeElf({{kDataFirst, addressWords(kDataFirst, kDataEnd)}}));
  const kamata::assets::LoaderRelease& release = kamata::assets::knownReleases()[0].loader;
  const auto constants = load::loadGameConstants(image, release);
  CHECK(constants.ok());
  if (!constants.ok()) return;
  const std::uint32_t gp = release.globalPointer;
  CHECK(constants.value.positionScale == 16.0f);
  CHECK(floatToBits(constants.value.timeStep) == gp - release.timeStepSourceBelowGlobalPointer);
  CHECK(floatToBits(constants.value.drivetrain.engine.clutchThreshold) == gp - 0x7A0C);
  CHECK(floatToBits(constants.value.drivetrain.engine.limitScale) == gp - 0x7A0C + 56);
  CHECK(floatToBits(constants.value.statusCeilings[255]) == 0x2F55F0 + 4 * 255);
  CHECK(floatToBits(constants.value.particles.spots[17].w) == 0x2E2370 + 17 * 16 + 12);
  CHECK(floatToBits(constants.value.particles.ageing.pushScale) == gp - 0x7B80 && floatToBits(constants.value.particles.ageing.damping) == gp - 0x7B74);
  CHECK(floatToBits(constants.value.bodyStep.ranges[2].lowStep) == gp - 0x7D98 + 0x20 + 12);
  CHECK(floatToBits(constants.value.classUnits[15]) == 0x2E22E0 + 60);
  CHECK(floatToBits(constants.value.surfaceKinds[0]) == 0x2E22D0);
  // The two divisors the game keeps apart are read apart. Both are 65536 on the disc, so no replay hash or lockstep would notice a swap: this is the check.
  CHECK(floatToBits(constants.value.carDrawDivisor) == gp - 0x7A5C);
  CHECK(floatToBits(constants.value.streamDrawDivisor) == gp - 0x7A64);

  const auto atan = load::loadAtanTable(image);
  CHECK(atan.ok() && atan.value.size() == 16384 && floatToBits(atan.value[16383]) == 0x2E2820 + 4 * 16383);
  const auto pan = load::loadPanWeights(image);
  CHECK(pan.ok() && pan.value[0] == 0x0958 && pan.value[1] == 0x0031 && pan.value[127] == 0x0031);  // the halves of the word that holds the address
}

void testShortExecutablesAreRefused() {
  const kamata::assets::LoaderRelease& release = kamata::assets::knownReleases()[0].loader;
  // The file ends before the table of status ceilings: the failure names the first address it could not read.
  assets::ExecutableImage short1 = parsed(makeElf({{kDataFirst, addressWords(kDataFirst, 0x2F5700)}}));
  const auto constants = load::loadGameConstants(short1, release);
  CHECK(!constants.ok() && constants.error.find("0x") != std::string::npos);
  // The file holds the data section but not the table of the sound.
  assets::ExecutableImage noPan = parsed(makeElf({{kDataFirst, addressWords(kDataFirst, 0x300000)}}));
  CHECK(!load::loadPanWeights(noPan).ok());
  CHECK(!load::loadAtanTable(parsed(makeElf({{0x2E2820, addressWords(0x2E2820, 0x2E2900)}}))).ok());
}

// The executable's table of entry numbers: the class tables' first entries (62, 104, 146, then 0) and the players' (216, 219, ... 242).
constexpr std::array<std::uint32_t, 19> kEntryNumbers = {62, 104, 146, 0, 216, 219, 222, 225, 228, 231, 234, 235, 236, 237, 238, 239, 240, 241, 242};

assets::ExecutableImage entryTableImage() {
  std::vector<std::uint8_t> bytes(kEntryNumbers.size() * 4);
  for (std::size_t i = 0; i < kEntryNumbers.size(); ++i) put(bytes, 4 * i, kEntryNumbers[i], 4);
  return parsed(makeElf({{0x2F2828, bytes}}));
}

// The entry the loader reads for each mode, by the formulas of state 2 of 0x217678.
void testEntryNumbers() {
  const assets::ExecutableImage image = entryTableImage();
  const auto entry = [&](kamata::core::RaceMode mode, std::int32_t choice, std::int32_t classWord, std::int32_t group) {
    const auto result = load::classTableEntry(image, {mode, choice, classWord, group});
    CHECK(result.ok());
    return result.ok() && result.value ? static_cast<std::int64_t>(*result.value) : std::int64_t{-1};  // -1: no class table
  };
  CHECK(entry(kamata::core::RaceMode::GrandPrix, 1, 2, 3) == 104 + 2 * 7 + 3);
  CHECK(entry(kamata::core::RaceMode::Duel, 3, 5, 5) == 3 + 0xD1);
  CHECK(entry(kamata::core::RaceMode::PacMan, 0, 5, 5) == 0xD1);
  CHECK(entry(kamata::core::RaceMode::NinetyNineTrial, 2, 1, 3) == 2 * 7 + 3 + 0xBC);
  CHECK(entry(kamata::core::RaceMode::TwoPlayers, 0, 0, 0) == -1);
  CHECK(entry(kamata::core::RaceMode::TwoPlayers, 0, 1, 0) == 0xD7);
  CHECK(entry(kamata::core::RaceMode::Demo, 0, 0, 4) == 62 + 4 + 0x23);
  CHECK(entry(kamata::core::RaceMode::Demo, 0, 1, 4) == 104 + 4 + 0x23);
  CHECK(entry(kamata::core::RaceMode::TimeAttack, 0, 0, 0) == -1 && entry(kamata::core::RaceMode::FreeRun, 0, 0, 0) == -1);
  CHECK(!load::classTableEntry(image, {kamata::core::RaceMode::GrandPrix, 19, 0, 0}).ok());
  CHECK(!load::classTableEntry(image, {kamata::core::RaceMode::GrandPrix, -1, 0, 0}).ok());
  // The game adds 32-bit words; a choice whose sum does not fit an entry number is refused, not wrapped.
  CHECK(!load::classTableEntry(image, {kamata::core::RaceMode::GrandPrix, 0, INT32_MAX, 0}).ok() && !load::classTableEntry(image, {kamata::core::RaceMode::NinetyNineTrial, INT32_MAX, 0, INT32_MAX}).ok() && !load::classTableEntry(image, {kamata::core::RaceMode::Duel, INT32_MAX, 0, 0}).ok());
  CHECK(!load::playerSpecEntry(image, {0, INT32_MAX}).ok());
  CHECK(entry(kamata::core::RaceMode::GrandPrix, 0, 0, 0) == 62);  // mode 0 with the first of the table
  CHECK(!load::classTableEntry(parsed(makeElf({{0x200000, {1, 2, 3, 4}}})), {kamata::core::RaceMode::GrandPrix, 0, 0, 0}).ok());  // the table is not in the file

  CHECK(load::playerSpecEntry(image, {0, 0}).value == 216);
  CHECK(load::playerSpecEntry(image, {2, 1}).value == 223);
  CHECK(load::playerSpecEntry(image, {14, 0}).value == 242);
  CHECK(!load::playerSpecEntry(image, {15, 0}).ok() && !load::playerSpecEntry(image, {-1, 0}).ok() && !load::playerSpecEntry(image, {0, -300}).ok());
}

// A class table of 15 records of 0x114 bytes (4144 with the word the last record's launch share is): record `c` has the word `c` at +0x10C of its data.
std::vector<std::uint8_t> classTable() {
  std::vector<std::uint8_t> bytes(15 * 0x114 + 4, 0);
  const auto putFloat = [&](std::size_t at, float v) { put(bytes, at, floatToBits(v), 4); };
  for (std::size_t c = 0; c < 15; ++c) {
    const std::size_t record = c * 0x114, data = record + 4;
    put(bytes, data + 0x4, c, 4);                          // steering mode
    putFloat(data + 0xC, 1000.0f + static_cast<float>(c));   // mass
    putFloat(record + 0x108, 50.0f);                         // the mass tuning (the steering response word)
    putFloat(record + 0x10C, c == 0 ? -30.0f : 5.0f);        // the torque tuning
    for (std::size_t i = 0; i < 20; ++i) putFloat(data + 0x1C + 4 + 4 * i, 10.0f * static_cast<float>(i));  // the torque curve
    putFloat(data + 0xD0 + 4, 360.0f);                       // the handling's speed cap
    putFloat(data + 0x10C, 7.0f + static_cast<float>(c));    // the AI factor
    put(bytes, data + 0x1C + 0x78, 5, 4);                    // the gear count
  }
  putFloat(14 * 0x114 + 4 + 0x110, 0.25f);                   // the last record's launch share: the table's last word
  return bytes;
}

void testClassSpecifications() {
  auto data = std::make_unique<kamata::sim::SimData>();
  const auto classes = load::loadClassSpecifications(classTable());
  CHECK(classes.ok());
  if (!classes.ok()) return;
  for (std::size_t c = 0; c < classes.value.size(); ++c) load::placeSpecification(*data, c, classes.value[c]);
  CHECK(data->specs[0].mass == 1050.0f && data->specs[3].mass == 1053.0f && data->specs[14].mass == 1064.0f);
  CHECK(data->specs[2].steeringMode == 2 && data->specs[14].aiFactor == 21.0f && data->specs[14].launchShare == 0.25f);
  // The torque tuning is added to the twenty values and holds them at zero: -30 on 0, 10 and 20 gives zero (held), on 30 zero, on 40 ten.
  CHECK(data->engines[0].torqueCurve[0] == 0.0f && data->engines[0].torqueCurve[3] == 0.0f && data->engines[0].torqueCurve[4] == 10.0f && data->engines[0].torqueCurve[19] == 160.0f);
  CHECK(data->engines[1].torqueCurve[0] == 5.0f && data->engines[1].torqueCurve[19] == 195.0f);
  // The handling record is scaled once and its flag set; nothing of the players' slots is made.
  CHECK(data->handlings[4].speedCap == 360.0f * kamata::sim::kGameCarPhysicsConstants.handlingScale && data->specs[4].handlingScaled == 1);
  CHECK(data->specs[kamata::sim::kClassSpecCount].mass == 0.0f);

  std::vector<std::uint8_t> shortTable = classTable();
  shortTable.pop_back();
  CHECK(!load::loadClassSpecifications(shortTable).ok());

  std::vector<std::uint8_t> noGears = classTable();
  put(noGears, 3 * 0x114 + 4 + 0x1C + 0x78, 0, 4);  // class 3 has no gears
  CHECK(load::loadClassSpecifications(noGears).error.find("class 3") != std::string::npos);
  put(noGears, 3 * 0x114 + 4 + 0x1C + 0x78, 9, 4);  // or more than the engine data holds
  CHECK(!load::loadClassSpecifications(noGears).ok());
}

void testPlayerSpecification() {
  std::vector<std::uint8_t> entry(0x10C, 0);
  put(entry, 4 + 0xC, floatToBits(1200.0f), 4);
  put(entry, 4 + 0xD0 + 4, floatToBits(180.0f), 4);
  put(entry, 4 + 0x1C + 0x78, 6, 4);
  auto data = std::make_unique<kamata::sim::SimData>();
  const auto player = load::loadPlayerSpecification(entry);
  CHECK(player.ok());
  if (!player.ok()) return;
  load::placeSpecification(*data, kamata::sim::kClassSpecCount + 1, player.value);
  const std::size_t slot = kamata::sim::kClassSpecCount + 1;
  CHECK(data->specs[slot].mass == 1200.0f && data->specs[slot].handlingScaled == 1);
  CHECK(data->specs[slot].aiFactor == 0.0f && data->specs[slot].launchShare == 0.0f);  // the words past the entry are the zeros of its sector
  CHECK(data->handlings[slot].speedCap == 180.0f * kamata::sim::kGameCarPhysicsConstants.handlingScale);
  CHECK(data->specs[kamata::sim::kClassSpecCount].mass == 0.0f);  // player 0 is not touched
  CHECK(data->specs[0].mass == 0.0f);  // the classes are not touched
  entry.push_back(0);
  CHECK(!load::loadPlayerSpecification(entry).ok());
  entry.pop_back();
  put(entry, 4 + 0x1C + 0x78, 0, 4);
  CHECK(!load::loadPlayerSpecification(entry).ok());
}

void testMenuChoice() {
  const auto choose = [](load::PlayerMenu menu) {
    const auto chosen = load::modelOfMenuChoice(menu);
    CHECK(chosen.ok());
    return chosen.value;
  };
  CHECK(choose({}).model == 0);
  CHECK(choose({.carClass = 0, .variant = 1}).model == 1);
  CHECK(choose({.carClass = 5, .variant = 1}).model == 11);
  CHECK(choose({.carClass = 6, .colour = 77}).model == 12 && !choose({.carClass = 6, .colour = 77}).colour);
  CHECK(choose({.carClass = 10}).model == 16 && !choose({.carClass = 10}).colour);  // the last class that keeps its model
  CHECK(choose({.carClass = 11}).model == 0x11 && choose({.carClass = 11}).colour == 0);
  CHECK(choose({.carClass = 12}).model == 0x11 && choose({.carClass = 12}).colour == 1);
  CHECK(!load::modelOfMenuChoice({.carClass = -1}).ok() && !load::modelOfMenuChoice({.carClass = INT32_MAX}).ok() && !load::modelOfMenuChoice({.carClass = 0x80}).ok());
}

// A class table whose record r holds the car entry {model r % 12, variant r % 3, part set r % 2, colour 100 + r, number 200 + r}.
std::vector<std::uint8_t> carListTable() {
  std::vector<std::uint8_t> bytes(15 * 0x114 + 4, 0);
  for (std::size_t r = 0; r < 15; ++r) {
    const std::size_t at = r * 0x114;
    put(bytes, at + 0xF4, r % 12, 4);
    put(bytes, at + 0xF8, r % 3, 4);
    put(bytes, at + 0xFC, r % 2, 4);
    put(bytes, at + 0x100, 100 + r, 4);
    put(bytes, at + 0x104, 200 + r, 4);
  }
  put(bytes, 13 * 0x114 + 0xF4, 14, 4);  // record 13 is a model from 12 up: no number
  return bytes;
}

void testGridEntries() {
  const std::vector<std::uint8_t> table = carListTable();
  load::RaceSelection input{.mode = kamata::core::RaceMode::Demo, .classWord = 0, .group = 3, .carCount = 3, .playerCount = 0, .computerCars = 3};
  auto entries = load::gridEntries(input, table);
  CHECK(entries.ok());
  if (!entries.ok()) return;
  CHECK(entries.value[2].model == 2 && entries.value[2].bodyVariant == 2 && entries.value[2].partSet == 0 && entries.value[2].colour == 102 && entries.value[2].number == 202);
  CHECK(entries.value[3].model == 0 && entries.value[3].number == 0);  // beyond the cars of the race: nothing

  // Two players, then computer cars from the record the mode picks: mode 1 takes record `classWord`, mode 5 record 8, mode 6 `(classWord - 1) * 4`.
  input = {.mode = kamata::core::RaceMode::Duel, .classWord = 2, .carCount = 4, .playerCount = 1, .computerCars = 3};
  input.players[0] = {.carClass = 3, .variant = 1, .bodyVariant = 4, .partSet = 5, .colour = 6, .number = 7};
  entries = load::gridEntries(input, table);
  CHECK(entries.ok() && entries.value[0].model == 7 && entries.value[0].bodyVariant == 4 && entries.value[0].partSet == 5 && entries.value[0].colour == 6 && entries.value[0].number == 7);
  CHECK(entries.ok() && entries.value[1].model == 2 && entries.value[3].model == 4);
  input.mode = kamata::core::RaceMode::PacMan;
  entries = load::gridEntries(input, table);
  CHECK(entries.ok() && entries.value[1].model == 8 && entries.value[3].model == 10);
  input.mode = kamata::core::RaceMode::TwoPlayers;
  input.classWord = 2;
  entries = load::gridEntries(input, table);
  CHECK(entries.ok() && entries.value[1].model == 4);
  input.playerCount = 0;
  input.computerCars = 4;
  input.mode = kamata::core::RaceMode::Duel;
  input.classWord = 13;
  CHECK(!load::gridEntries(input, table).ok());  // the records run out: 13 to 16 of 15
  input.computerCars = 2;
  entries = load::gridEntries(input, table);  // records 13 and 14: record 13 is the model 14, which has no number word
  CHECK(entries.ok() && entries.value[0].model == 14 && entries.value[0].number == -1 && entries.value[1].model == 2 && entries.value[1].number == 214);

  // A race of the first mode on a course group under 6 gives the cars of the first car's model its variant; with none, the cars of the model two on (in its
  // six) become that model with the variant.
  input = {.mode = kamata::core::RaceMode::GrandPrix, .classWord = 0, .group = 2, .carCount = 4, .playerCount = 1, .computerCars = 3};
  input.players[0] = {.carClass = 0, .variant = 0, .bodyVariant = 2};  // model 0, variant 2
  entries = load::gridEntries(input, table);  // the computer cars are the models 0, 1, 2 with variants 0, 1, 2
  CHECK(entries.ok() && entries.value[1].model == 0 && entries.value[1].bodyVariant == 2 && entries.value[2].bodyVariant == 1 && entries.value[3].model == 2);
  input.players[0] = {.carClass = 0, .variant = 1, .bodyVariant = 2};  // model 1: record 1 shares it, so only that car changes
  entries = load::gridEntries(input, table);
  CHECK(entries.ok() && entries.value[2].bodyVariant == 2 && entries.value[1].bodyVariant == 0);
  input.players[0] = {.carClass = 1, .variant = 0, .bodyVariant = 2};  // model 2 is shared by record 2
  input.computerCars = 1;
  input.carCount = 2;
  entries = load::gridEntries(input, table);  // the one computer car has the model 0, paired with 2 -> not shared: no change
  CHECK(entries.ok() && entries.value[1].model == 0);
  input.group = 6;  // groups from 6 up are not rearranged
  input.players[0] = {.carClass = 0, .variant = 0, .bodyVariant = 2};
  input.computerCars = 3;
  input.carCount = 4;
  entries = load::gridEntries(input, table);
  CHECK(entries.ok() && entries.value[1].bodyVariant == 0);

  // Hub words that would wrap the arithmetic of the record numbers are refused, not wrapped.
  CHECK(!load::gridEntries({.mode = kamata::core::RaceMode::Duel, .classWord = INT32_MAX, .carCount = 1, .computerCars = 1}, table).ok());
  CHECK(!load::gridEntries({.mode = kamata::core::RaceMode::TwoPlayers, .classWord = INT32_MIN, .carCount = 1, .computerCars = 1}, table).ok());
  CHECK(!load::gridEntries({.mode = kamata::core::RaceMode::TwoPlayers, .classWord = 0, .carCount = 1, .computerCars = 1}, table).ok());  // record -4
  CHECK(load::gridEntries({.mode = kamata::core::RaceMode::TwoPlayers, .classWord = 1, .carCount = 1, .computerCars = 1}, table).ok());
  load::RaceSelection badClass{.mode = kamata::core::RaceMode::GrandPrix, .carCount = 1, .playerCount = 1};
  badClass.players[0].carClass = 0x80;
  CHECK(!load::gridEntries(badClass, table).ok());
}

void testSelection() {
  const auto valid = [](kamata::load::RaceSelection s) { return load::validateSelection(s).ok(); };
  CHECK(valid({.mode = kamata::core::RaceMode::GrandPrix, .group = 6, .carCount = 14, .playerCount = 1, .computerCars = 13}));
  CHECK(valid({.mode = kamata::core::RaceMode::Demo, .group = 0, .carCount = 10, .computerCars = 10}));
  CHECK(!valid({.group = 7}) && !valid({.group = -1}));
  CHECK(!valid({.playerCount = 3}) && !valid({.playerCount = -1}));
  CHECK(!valid({.carCount = 15, .computerCars = 15}) && !valid({.carCount = 14, .playerCount = 2, .computerCars = 13}));
  CHECK(!valid({.carCount = 2, .computerCars = 1}) && !valid({.carCount = -1}) && !valid({.computerCars = -1}));
  // The menu's class and round pick an entry of the rank table (6 classes of 4 rounds): the last entry is valid, one past either bound and a negative are refused.
  CHECK(valid({.carCount = 14, .playerCount = 1, .computerCars = 13, .menuClass = 5, .menuRound = 3}));
  CHECK(!valid({.carCount = 14, .playerCount = 1, .computerCars = 13, .menuClass = 6}) && !valid({.carCount = 14, .playerCount = 1, .computerCars = 13, .menuRound = 4}));
  CHECK(!valid({.carCount = 14, .playerCount = 1, .computerCars = 13, .menuClass = -1}) && !valid({.carCount = 14, .playerCount = 1, .computerCars = 13, .menuRound = -1}));
  CHECK(load::rankTableEntry({.menuClass = 2, .menuRound = 3}) == 11);
}

void testPaired() {
  // The model paired with a first car's own (two on, round its group of six): 1 with 3, 5 with 1, 7 with 9, 11 with 7; the cars of it become the first car's.
  const std::vector<std::uint8_t> table = carListTable();
  load::RaceSelection input{.mode = kamata::core::RaceMode::GrandPrix, .classWord = 0, .group = 0, .carCount = 3, .playerCount = 1, .computerCars = 2};
  input.players[0] = {.carClass = 2, .variant = 0, .bodyVariant = 1};  // model 4
  auto entries = load::gridEntries(input, table);  // computer cars: models 0 and 1: nothing is model 4, and the pair of 4 is 0
  CHECK(entries.ok() && entries.value[1].model == 4 && entries.value[1].bodyVariant == 1 && entries.value[2].model == 1);
}

void testCarModel() {
  std::vector<std::uint8_t> file(0x100, 0);
  put(file, 4, 0x40, 4);  // the measures at 0x40
  put(file, 0x40 + 0x0, floatToBits(1.5f), 4);
  put(file, 0x40 + 0x14, floatToBits(2.5f), 4);
  put(file, 0x40 + 0x30 + 8, floatToBits(-3.0f), 4);
  put(file, 0x40 + 0x6C, floatToBits(4.0f), 4);
  const auto model = load::loadCarModel(file);
  CHECK(model.ok() && model.value.sideFirst == 1.5f && model.value.reachFront == 2.5f && model.value.anchors[1].z == -3.0f && model.value.travelSecond == 4.0f);
  put(file, 4, 0xF8, 4);  // the record would end past the file
  CHECK(!load::loadCarModel(file).ok());
  CHECK(!load::loadCarModel(std::span<const std::uint8_t>(file).first(6)).ok());
}

void testRaceTables() {
  CHECK(load::lineUpEntry(kEntries, kamata::core::RaceMode::Duel, 3) == 0xD7u && load::lineUpEntry(kEntries, kamata::core::RaceMode::PacMan, 0) == 0xD4u && !load::lineUpEntry(kEntries, kamata::core::RaceMode::GrandPrix, 0) && !load::lineUpEntry(kEntries, kamata::core::RaceMode::Demo, 0) && !load::lineUpEntry(kEntries, kamata::core::RaceMode::Duel, -1));
  std::vector<std::uint8_t> table(15 * 8, 0);
  put(table, 8 * 14, 11, 4);
  put(table, 8 * 14 + 4, static_cast<std::uint32_t>(-5), 4);
  const auto limits = load::loadLineUp(table);
  CHECK(limits.ok() && limits.value[14].leading == 11 && limits.value[14].trailing == -5 && limits.value[0].leading == 0);
  CHECK(!load::loadLineUp(std::span<const std::uint8_t>(table).first(119)).ok());

  const auto race = load::timeLimitPlace(kEntries, kamata::core::RaceMode::GrandPrix, 2, 3, 4);
  CHECK(race && race->entry == 0xF4 && race->offset == 3 * 0x3F + 4 * 9);
  const auto trial = load::timeLimitPlace(kEntries, kamata::core::RaceMode::NinetyNineTrial, 0, 2, 5);
  CHECK(trial && trial->entry == 0xF5 && trial->offset == 2 * 0x129);
  CHECK(!load::timeLimitPlace(kEntries, kamata::core::RaceMode::GrandPrix, 1, 0, 0) && !load::timeLimitPlace(kEntries, kamata::core::RaceMode::Demo, 2, 0, 0));
  std::vector<std::uint8_t> limitsEntry(0x80, 0);
  limitsEntry[0x3F] = 9;
  CHECK(load::loadTimeLimit(limitsEntry, {0xF4, 0x3F}).value == 9 && !load::loadTimeLimit(limitsEntry, {0xF4, 0x80}).ok());
  CHECK(!load::loadTimeLimit(limitsEntry, {0xF4, -1}).ok() && !load::loadTimeLimit(limitsEntry, {0xF5, std::int64_t{1} << 40}).ok());  // the hub's words, wide
  const auto huge = load::timeLimitPlace(kEntries, kamata::core::RaceMode::NinetyNineTrial, 0, INT32_MAX, 0);
  CHECK(huge && !load::loadTimeLimit(limitsEntry, *huge).ok());
  // The time extensions (0x2149E0's table): the nine bytes of the oval's row and the 0x129 of the 99 Trial's, from the place's offset; a table that leaves its entry is refused.
  CHECK(race->count == 9 && trial->count == 0x129);
  for (std::size_t i = 0; i < limitsEntry.size(); ++i) limitsEntry[i] = static_cast<std::uint8_t>(i);
  const auto nine = load::loadTimeExtensions(limitsEntry, {0xF4, 0x3F, 9});
  CHECK(nine.ok() && nine.value.size() == 9 && nine.value.front() == 0x3F && nine.value.back() == 0x47);
  CHECK(load::loadTimeExtensions(limitsEntry, {0xF4, 0x77, 9}).ok() && !load::loadTimeExtensions(limitsEntry, {0xF4, 0x78, 9}).ok() && !load::loadTimeExtensions(limitsEntry, {0xF4, -1, 9}).ok());
  CHECK(!load::loadTimeExtensions(limitsEntry, *trial).ok() && !load::loadTimeExtensions(limitsEntry, *huge).ok());
  CHECK(load::classCountOf(carListTable()).ok() && !load::classCountOf({}).ok());
}

// A race whose entries cannot be read fails naming what it was reading.
void testRaceDataFailures() {
  std::vector<std::uint8_t> bytes = addressWords(kDataFirst, kDataEnd);
  for (std::size_t i = 0; i < kEntryNumbers.size(); ++i) put(bytes, 0x2F2828 - kDataFirst + 4 * i, kEntryNumbers[i], 4);
  const assets::ExecutableImage image = parsed(makeElf({{kDataFirst, bytes}}));
  const load::EntryReader failing = [](std::uint32_t entry) { return kamata::core::Outcome<std::vector<std::uint8_t>>::failure("no entry " + std::to_string(entry)); };
  const auto race = load::loadRaceData(kamata::assets::knownReleases()[0], image, {.mode = kamata::core::RaceMode::GrandPrix, .carCount = 1, .computerCars = 1}, failing);
  CHECK(!race.ok() && race.error.find("the class table (entry 62)") != std::string::npos);
  const auto none = load::loadRaceData(kamata::assets::knownReleases()[0], image, {.mode = kamata::core::RaceMode::TimeAttack, .group = 9}, failing);
  CHECK(!none.ok() && none.error.find("the course group 9") != std::string::npos);
  const kamata::assets::ReleaseInfo stranger{"another release", "SLES_000.00", "R5.ALL", 0, 0};
  CHECK(!load::loadRaceData(stranger, image, {}, failing).ok());
}

// The table of ranges the sound loader reads out of the executable's code (load/sound_ranges_load.h): a made-up image that holds the template's instructions at its places, the
// numbers read from the immediates, the first word copied from the word 0x40 on, and the refusals (a place with another instruction, a store into another word).
void testSoundRanges() {
  constexpr std::uint32_t kCode = 0x29BDB8, kEnd = 0x29C1D8;
  // The template of the US release, copied from the loader's own (rows: word offset, source place, store place): this test proves the reader's mechanics and refusals; that the
  // template is the game's is proved by `v1_load_check` against the snapshots' memory.
  struct Row { std::uint32_t offset, source, store; };
  const std::vector<Row> rows = {{4, 0x29bfa4, 0x29bfd4}, {8, 0x29bfb8, 0x29bfe0}, {12, 0x29bfdc, 0x29bff0}, {16, 0x29bfec, 0x29c004}, {20, 0x29bff8, 0x29c010}, {24, 0x29c00c, 0x29c01c}, {28, 0x29c018, 0x29c028},
                                 {32, 0x29c024, 0x29c034}, {36, 0x29c030, 0x29c040}, {40, 0x29c03c, 0x29c04c}, {44, 0x29c048, 0x29c058}, {48, 0x29c054, 0x29c064}, {52, 0x29c060, 0x29c070}, {56, 0x29beec, 0x29c184},
                                 {60, 0x29bfd0, 0x29c174}, {64, 0x29bec4, 0x29bed8}, {68, 0x29bf0c, 0x29c188}, {72, 0x29becc, 0x29c1c8}, {76, 0x29bedc, 0x29c1cc}, {80, 0x29bf7c, 0x29c178}, {84, 0x29bf9c, 0x29c17c},
                                 {88, 0x29becc, 0x29c18c}, {92, 0x29bedc, 0x29c190}, {96, 0x29bfc0, 0x29c194}, {100, 0x29bfac, 0x29c198}, {104, 0x29bfe4, 0x29c19c}, {108, 0x29c06c, 0x29c180}};
  const auto image = [&](const std::function<void(std::vector<std::uint32_t>&)>& change) {
    std::vector<std::uint32_t> words((kEnd - kCode) / 4, 0);
    const auto set = [&](std::uint32_t pc, std::uint32_t w) { words[(pc - kCode) / 4] = w; };
    set(0x29be5c, 0x3C0A01E3);  // lui t2,0x1E3
    set(0x29be64, 0x25436580);  // addiu v1,t2,0x6580
    set(0x29c13c, 0x3C0A01E3);
    set(0x29c154, 0x8C7E0040);  // lw fp,0x40(v1)
    set(0x29c158, 0xAD5E6580);  // sw fp,0x6580(t2)
    for (const Row& r : rows) {
      const std::uint32_t reg = 8 + (r.source / 4) % 8;  // a register and a number for each source (two words share one)
      set(r.source, 0x24000000u | reg << 16 | (100 + (r.source - kCode) / 4));  // addiu reg,zero,number
      set(r.store, 0xAC600000u | reg << 16 | r.offset);                         // sw reg,offset(v1)
    }
    if (change) change(words);
    std::vector<std::uint8_t> bytes;
    for (const std::uint32_t w : words)
      for (int k = 0; k < 4; ++k) bytes.push_back(static_cast<std::uint8_t>(w >> (8 * k)));
    return parsed(makeElf({{kCode, bytes}}));
  };
  const auto good = load::loadSoundRanges(image({}));
  CHECK(good.ok());
  if (good.ok()) {
    const auto number = [](std::uint32_t source) { return static_cast<std::int32_t>(100 + (source - 0x29BDB8) / 4); };
    CHECK(good.value[0].first == number(0x29bec4) && good.value[0].second == number(0x29bfa4));  // word 0 copies the word at 0x40, word 1 is the offset 4's
    CHECK(good.value[1].first == number(0x29bfb8) && good.value[1].second == number(0x29bfdc));
    CHECK(good.value[sim::kSoundRangeSelectors].first == number(0x29beec) && good.value[sim::kSoundRangeSelectors].second == number(0x29bfd0));
  }
  const auto refused = [&](std::uint32_t pc, std::uint32_t word) {
    const auto r = load::loadSoundRanges(image([&](std::vector<std::uint32_t>& w) { w[(pc - kCode) / 4] = word; }));
    return !r.ok() && r.error.find("template") != std::string::npos;
  };
  CHECK(refused(0x29be5c, 0));                  // the table's high half
  CHECK(refused(0x29bfa4, 0x34000000u | 5 << 16));  // an ori in place of the addiu
  CHECK(refused(0x29bfd4, 0xAC600000u | 8 << 16 | 8));  // a store to another word
  CHECK(refused(0x29c154, 0x8C7E0044));         // the first word's load
}

// The levels the sound ramps are raised to (load/sound_levels_load.h): a made-up image with the template's instructions, the four bases read from the `ori` immediates and the selectors from the
// data, the decibel steps of a table (a base of 40000: the base at step 12, 1 dB a step, 0 at step 0, the up steps cut at 0xFFFF) and the refusals.
void testSoundLevels() {
  constexpr std::uint32_t kCode = 0x29BDB8, kEnd = 0x29C1D8, kSelectors = 0x334380;
  const auto image = [&](const std::function<void(std::vector<std::uint32_t>&)>& change, std::vector<std::uint8_t> selectors = {13, 12, 5, 0}) {
    std::vector<std::uint32_t> words((kEnd - kCode) / 4, 0);
    const auto set = [&](std::uint32_t pc, std::uint32_t w) { words[(pc - kCode) / 4] = w; };
    set(0x29be84, 0x3C1601E3);  // lui s6,0x1E3
    set(0x29be9c, 0x26C86780);  // addiu t0,s6,0x6780
    set(0x29bf8c, 0x340F0000u | 0xB17B);  // ori t7,zero,0xB17B
    set(0x29c130, 0xAECF6780);  // sw t7,0x6780(s6)
    set(0x29bf84, 0x34060000u | 0x8E23);  // ori a2,zero,0x8E23
    set(0x29bfb0, 0xAD060004);            // sw a2,4(t0)
    set(0x29bf94, 0x340A0000u | 0xB53B);  // ori t2,zero,0xB53B
    set(0x29bfbc, 0xAD0A0008);            // sw t2,8(t0)
    set(0x29bfc8, 0x340A0000u | 0xAB18);  // ori t2,zero,0xAB18
    set(0x29c134, 0xAD0A000C);            // sw t2,0xC(t0)
    if (change) change(words);
    std::vector<std::uint8_t> bytes;
    for (const std::uint32_t w : words)
      for (int k = 0; k < 4; ++k) bytes.push_back(static_cast<std::uint8_t>(w >> (8 * k)));
    return parsed(makeElf({{kCode, bytes}, {kSelectors, selectors}}));
  };
  const auto good = load::loadRampLevels(image({}));
  CHECK(good.ok());
  if (good.ok()) {
    const sim::RampLevels& levels = good.value;
    CHECK(levels.selector[0] == 13 && levels.selector[1] == 12 && levels.selector[2] == 5 && levels.selector[3] == 0);
    CHECK(levels.table[0][12] == 0xB17B && levels.table[1][12] == 0x8E23 && levels.table[2][12] == 0xB53B);
    for (const std::uint16_t step : levels.table[3]) CHECK(step == 0xAB18);  // ramp 3: every step is its base
    CHECK(levels.table[0][0] == 0 && levels.table[0][13] > levels.table[0][12] && levels.table[0][12] > levels.table[0][11] && levels.table[0][11] > levels.table[0][1]);
    CHECK(sim::rampLevel(levels, 3) == 0xAB18 && sim::rampLevel(levels, 4) == sim::kFullRampLevel && sim::rampLevel(levels, 1) == 0x8E23);
  }
  const auto made = load::decibelLevels(40000);
  CHECK(made.ok());
  const auto& steps = made.value;
  CHECK(steps[12] == 40000 && steps[0] == 0);
  CHECK(steps[13] == 44880 && steps[14] == 50357 && steps[15] == 56501);  // 40000 * 10^(1/20), 10^(2/20), 10^(3/20), cut to whole numbers
  CHECK(steps[11] == 35650 && steps[1] < steps[2]);                       // 40000 * 10^(-1/20)
  CHECK(load::decibelLevels(60000).ok() && load::decibelLevels(60000).value[13] == 0xFFFF);  // above the half-word the step is cut
  CHECK(load::decibelLevels(0).ok() && load::decibelLevels(0).value[13] == 0);
  CHECK(!load::decibelLevels(-1).ok() && !load::decibelLevels(0x10000).ok());
  // The exact form against the doubles on a spread of bases: every step is the whole number of the value or one off it at most (the doubles' own rounding).
  for (std::int32_t base = 1; base <= 0xFFFF; base += 977) {
    const auto table = load::decibelLevels(base);
    if (!table.ok()) continue;  // refused as too near a whole number: the next check
    for (int step = 1; step < 16; ++step) {
      const double value = base * std::pow(10.0, (step - 12) / 20.0);
      const double whole = value >= 65536.0 ? 65535.0 : std::floor(value);
      CHECK(std::abs(static_cast<double>(table.value[static_cast<std::size_t>(step)]) - whole) <= 1.0);
    }
  }
  // Within a relative 2^-30 of a whole number the value is refused: 6302 * 10^(-7/20) is such a number (step 5), found by an exact search, not by the game's doubles.
  const auto near = load::decibelLevels(6302);
  CHECK(!near.ok() && near.error.find("too near a whole number") != std::string::npos);
  const auto refused = [&](std::uint32_t pc, std::uint32_t word) {
    const auto r = load::loadRampLevels(image([&](std::vector<std::uint32_t>& w) { w[(pc - kCode) / 4] = word; }));
    return !r.ok() && r.error.find("template") != std::string::npos;
  };
  CHECK(refused(0x29be84, 0));                        // the table's high half
  CHECK(refused(0x29bf8c, 0x24000000u | 15 << 16));  // an addiu in place of the ori
  CHECK(refused(0x29bfbc, 0xAD0A000C));              // a store to another word
  CHECK(refused(0x29be9c, 0x26C86781));              // the table's address completed by another addiu
  const auto badSelector = load::loadRampLevels(image({}, {13, 12, 16, 0}));
  CHECK(!badSelector.ok() && badSelector.error.find("volume setting") != std::string::npos);  // a selector beyond the 16 steps is refused at load, not mid-race
  const auto far = load::loadRampLevels(image([&](std::vector<std::uint32_t>& w) { w[(0x29bf8c - kCode) / 4] = 0x340F0000u | 6302; }));
  CHECK(!far.ok() && far.error.find("too near") != std::string::npos);  // a base the exact form refuses is the loader's refusal
}

// The cars' sound records the loader is told (load/car_sound_records.h, the game's 0x217528) and what the loader leaves of them (`loadedCarSound`): the players' two menu words, the
// computer cars from the third record whatever the number of players, the model number's half and its odd class, the later models, the selector byte; and the refusals. That the
// rule is the game's is `v1_load_check`'s (the first call's memory of the four recordings).
void testCarSoundRecords() {
  load::RaceSelection selection;
  selection.playerCount = 1;
  selection.computerCars = 4;
  selection.group = 0x103;
  selection.players[0].carClass = 4;
  selection.players[0].variant = 2;
  load::GridEntries entries{};
  const std::int32_t models[4] = {0, 5, 12, 17};
  for (std::size_t c = 0; c < 4; ++c) entries[1 + c].model = models[c];
  const auto made = load::carSoundRecordsOf(selection, entries);
  CHECK(made.ok());
  if (!made.ok()) return;
  const auto& cars = made.value.cars;
  CHECK(cars[0].active && cars[0].model == 4 && cars[0].carClass == 2);  // the player's class of car and variant
  CHECK(!cars[1].active && cars[1].model == 0 && cars[1].carClass == 0);  // the second player's record: nobody
  CHECK(cars[2].active && cars[2].model == 0 && cars[2].carClass == 0);   // an even number: half of it, class 0
  CHECK(cars[3].active && cars[3].model == 2 && cars[3].carClass == 2);   // an odd one: its half rounded down, and the last player's variant
  CHECK(cars[4].active && cars[4].model == 6 && cars[4].carClass == 0);   // from 12: less 6
  CHECK(cars[5].active && cars[5].model == 11 && cars[5].carClass == 0);
  CHECK(!cars[6].active && made.value.rangeSelector == 3);                // the low byte of the course group
  selection.playerCount = 0;
  const auto none = load::carSoundRecordsOf(selection, entries);
  CHECK(none.ok() && !none.value.cars[0].active && none.value.cars[3].carClass == 0 && none.value.cars[2].model == 0);
  entries[0].model = 5;
  const auto odd = load::carSoundRecordsOf(selection, entries);
  CHECK(odd.ok() && odd.value.cars[2].carClass == 1);  // no player: the class an odd number takes is 1
  selection.computerCars = 19;                         // the records after the players' two hold 18
  CHECK(!load::carSoundRecordsOf(selection, entries).ok());
  selection.computerCars = 1;
  entries[0].model = -1;
  CHECK(!load::carSoundRecordsOf(selection, entries).ok());

  // What the loader leaves: a car that does not sound is not touched; model and class are clamped; mode 1 with the hub's word 4 moves the other cars' models down and clears their class.
  load::SoundLoadRequest request;
  const load::EngineCarSound big{true, 200, 9}, off{false, 200, 9};
  CHECK(load::loadedCarSound(0, big, request).model == 14 && load::loadedCarSound(0, big, request).carClass == 2);
  CHECK(load::loadedCarSound(3, off, request).model == 200 && load::loadedCarSound(3, off, request).carClass == 9);
  request.mode = kamata::core::RaceMode::Duel;
  request.difficulty = 4;
  CHECK(load::loadedCarSound(3, load::EngineCarSound{true, 8, 1}, request).model == 2 && load::loadedCarSound(3, load::EngineCarSound{true, 8, 1}, request).carClass == 0);
  CHECK(load::loadedCarSound(1, load::EngineCarSound{true, 8, 1}, request).model == 8);  // a player's car is not moved
}

// The cars' sound's data (load/car_sound_load.h): the constants at the global pointer's offsets, the table of pitch steps, the still vector, the percents of the engines made by the
// template of 0x29BDB8's stores, and the defaults; and the refusals. The template is the US release's, copied from the loader's own: this test proves the reader's mechanics; that it is
// the game's is proved by V4 (the 311 words of the oracle's memory) and the first call's memory.
void testCarSoundData() {
  constexpr std::uint32_t kGp = 0x33A670, kFirstBelow = 0x6E28, kLastBelow = 0x6CE0, kPitchSteps = 0x310A70, kStill = 0x312280, kCode = 0x29BDB8, kCodeEnd = 0x29C110;
  struct Store { std::uint32_t index, source, store; };
  const std::vector<Store> stores = {{4, 0x29bde4, 0x29be10}, {6, 0x29bdd4, 0x29be60}, {7, 0x29bddc, 0x29be94}, {9, 0x29bddc, 0x29be18}, {15, 0x29bdd4, 0x29be20}, {16, 0x29bdec, 0x29be28},
                                     {17, 0x29bdf4, 0x29be30}, {18, 0x29bdfc, 0x29be38}, {19, 0x29bdcc, 0x29bee0}, {20, 0x29be04, 0x29be40}, {21, 0x29bdcc, 0x29bef0}, {22, 0x29be0c, 0x29be48},
                                     {23, 0x29bdcc, 0x29be50}, {32, 0x29be34, 0x29bf64}, {33, 0x29be3c, 0x29bf70}, {35, 0x29be44, 0x29bf80}, {36, 0x29be7c, 0x29bfd8}, {40, 0x29be74, 0x29bf90},
                                     {41, 0x29be8c, 0x29bfa0}, {42, 0x29be7c, 0x29bfa8}, {43, 0x29bea4, 0x29bfb4}, {44, 0x29beac, 0x29bfc4}, {80, 0x29be34, 0x29c0bc}, {81, 0x29be34, 0x29c0c0},
                                     {82, 0x29be34, 0x29c0c4}, {83, 0x29be34, 0x29c0ac}, {90, 0x29beb4, 0x29c10c}, {91, 0x29beb4, 0x29c0b0}};
  const auto words = [](std::uint32_t first, std::uint32_t end, const std::function<std::uint32_t(std::uint32_t)>& wordAt) {
    std::vector<std::uint8_t> bytes(end - first);
    for (std::uint32_t a = first; a < end; a += 4) put(bytes, a - first, wordAt(a), 4);
    return bytes;
  };
  const auto image = [&](const std::function<void(std::vector<std::uint8_t>&)>& changeCode, bool withConstants) {
    std::vector<std::uint8_t> code = words(kCode, kCodeEnd, [](std::uint32_t) { return 0u; });
    const auto set = [&](std::uint32_t pc, std::uint32_t w) { put(code, pc - kCode, w, 4); };
    set(0x29bdbc, 0x3C0301E3);  // lui v1,0x1E3
    set(0x29bdc0, 0x246265F0);  // addiu v0,v1,0x65F0
    for (const Store& st : stores) {
      const std::uint32_t reg = 8 + (st.source / 4) % 8;                     // a register for each source (two words share one)
      set(st.source, 0x24000000u | reg << 16 | (7 + st.index));              // addiu reg,zero,7 + index
      set(st.store, 0xAC400000u | reg << 16 | 4 * st.index);                 // sw reg,4 * index(v0)
    }
    // The engines' five ceilings (0x1E37450) in the same function, with numbers of the test's own: [1], [3], [4] by addiu, [2] by ori (read unsigned), [0] kept in gp - 0x62E0 and read back.
    set(0x29be4c, 0x3C0901E3);  // lui t1,0x1E3
    set(0x29be54, 0x25277450);  // addiu a3,t1,0x7450
    set(0x29be1c, 0x240403E9);  // addiu a0,zero,1001
    set(0x29be88, 0xACE40004);  // sw a0,4(a3)
    set(0x29bed4, 0x340A9001);  // ori t2,zero,0x9001
    set(0x29bee8, 0xACEA0008);  // sw t2,8(a3)
    set(0x29bee4, 0x241E03EB);  // addiu fp,zero,1003
    set(0x29bef8, 0xACFE000C);  // sw fp,12(a3)
    set(0x29befc, 0x240603EC);  // addiu a2,zero,1004
    set(0x29bf08, 0xACE60010);  // sw a2,16(a3)
    set(0x29be14, 0x240303E8);  // addiu v1,zero,1000
    set(0x29be58, 0xAF839D20);  // sw v1,-0x62E0(gp)
    set(0x29c0a8, 0x8F9E9D20);  // lw fp,-0x62E0(gp)
    set(0x29c0b8, 0xAD3E7450);  // sw fp,0x7450(t1)
    if (changeCode) changeCode(code);
    std::vector<SegmentSpec> segments = {{kCode, code}, {kPitchSteps, words(kPitchSteps, kPitchSteps + 4 * sim::kPitchStepCount, [](std::uint32_t a) { return (a - kPitchSteps) / 4 + 1000; })},
                                         {kStill, words(kStill, kStill + 16, [](std::uint32_t a) { return floatToBits(static_cast<float>(a - kStill)); })}};
    if (withConstants)
      segments.push_back({kGp - kFirstBelow, words(kGp - kFirstBelow, kGp - kLastBelow + 4, [](std::uint32_t a) { return floatToBits(static_cast<float>(kGp - a)); })});
    return parsed(makeElf(segments));
  };
  const auto good = load::loadCarSoundData(image({}, true));
  CHECK(good.ok());
  if (good.ok()) {
    const sim::CarSoundData& d = good.value;
    CHECK(d.loaded == 1 && d.volumeCap == static_cast<float>(0x6D28));  // the cap of every effect's volume is one word, held once
    CHECK(d.hearing.heading.offset == static_cast<float>(0x6D24) && d.hearing.panWrapUp == static_cast<float>(0x6D0C) && d.hearing.higherFactor == static_cast<float>(0x6CE0));
    CHECK(d.cone.upper == static_cast<float>(0x6E04) && d.engineVolume.scaleOneScreen == static_cast<float>(0x6E28) && d.effectVolume.speedScale == static_cast<float>(0x6E1C));
    CHECK(d.contact.pan.turn == static_cast<float>(0x6D10) && d.landing.second.landScale == static_cast<float>(0x6D6C) && d.marksSplit.nearGain == static_cast<float>(0x6D44) && d.marksSplit.elevationShare == 1.0f);
    CHECK(d.pitchSteps[0] == 1000 && d.pitchSteps[511] == 1511);
    CHECK(d.stillVelocity.x == 0.0f && d.stillVelocity.y == 4.0f && d.stillVelocity.w == 12.0f);
    CHECK(d.enginePercents[4] == 11 && d.enginePercents[91] == 98 && d.enginePercents[5] == 0 && d.enginePercents[99] == 0);  // 7 + the index where the template stores, zero elsewhere
    CHECK((d.engineCeilings == std::array<std::int32_t, 5>{1000, 1001, 0x9001, 1003, 1004}));   // the ceilings, from the template of 0x29BDB8's stores
  }
  const auto refused = [&](std::uint32_t pc, std::uint32_t word) {
    const auto r = load::loadCarSoundData(image([&](std::vector<std::uint8_t>& c) { put(c, pc - kCode, word, 4); }, true));
    return !r.ok() && r.error.find("template") != std::string::npos;
  };
  CHECK(refused(0x29bdbc, 0));                          // the table's high half
  CHECK(refused(0x29bde4, 0x24000000u | 3 << 21 | 5));  // a number that is not made from zero
  CHECK(refused(0x29be10, 0));                          // a store that is not of that number into the table
  CHECK(refused(0x29be54, 0x25277460));                 // the ceilings' table at another address
  CHECK(refused(0x29bf08, 0xACE60014));                 // the fifth ceiling stored at another place
  CHECK(refused(0x29befc, 0x240703EC));                 // the fifth ceiling made in another register than the one stored
  CHECK(refused(0x29c0a8, 0x8F9E9D24));                 // the first ceiling read back from another word
  CHECK(refused(0x29be58, 0xAF849D20));                 // the first ceiling kept from another register than it was made in
  CHECK(refused(0x29c0b8, 0xAD3E7454));                 // the first ceiling stored at another place than the table's start
  CHECK(refused(0x29be14, 0x240403E8));                 // the first ceiling made in another register than $v1
  const auto absent = load::loadCarSoundData(image({}, false));
  CHECK(!absent.ok() && absent.error.find("constants") != std::string::npos);  // an executable without the constants' words
}

// The groups a bank makes (load/sound_load.h): the tones in the order of the programs, numbered from the table's first sound, the table's records for the first of them, the
// note and its fraction, the reverb flag and the sample reference; and the refusals.
void testBankGroups() {
  kamata::assets::SoundTone a, b, c;
  a.priority = 3, a.reverb = true, a.volume = 100, a.centreNote = 72, a.centreFine = 57, a.envelope = kamata::assets::decodeEnvelopeWords(0x80FF, 0x5FC9), a.sample = 4;
  b.priority = 9, b.reverb = false, b.volume = 20, b.centreNote = 60, b.centreFine = 130, b.envelope = kamata::assets::decodeEnvelopeWords(0x1234, 0xE0A5), b.sample = 0;
  c.sample = 1;
  kamata::assets::SoundBankTable source;
  source.header.programCount = 2;
  source.header.programs = {{.slot = 0, .tones = {a, b}}, {.slot = 1, .tones = {c}}};
  source.table.firstSound = 5;
  source.table.records = {{.attributes = 2, .kind = 1, .pitchSpread = 3}, {.attributes = 2, .kind = 2, .pitchSpread = 0}};
  std::vector<sim::SoundGroup> groups(12);
  groups[7].priority = 99;  // the third tone's group is made whole, whatever was there
  CHECK(load::makeBankGroups(0x38F, source, groups).ok());
  const sim::SoundGroup none{};
  CHECK(std::memcmp(&groups[4], &none, sizeof none) == 0 && std::memcmp(&groups[8], &none, sizeof none) == 0);
  CHECK(groups[5].priority == 3 && groups[5].kind == 1 && groups[5].startKind == 1 && groups[5].pitchSpread == 3 && groups[5].basePitch == 0x3C00 && groups[5].volume == 100);
  CHECK(groups[5].baseNote == (73 << 8 | 57) && groups[5].envelope == kamata::assets::decodeEnvelopeWords(0x80FF, 0x5FC9) && groups[5].sample == (core::SampleRef{0x38F, 4}));
  CHECK(groups[6].priority == 9 && groups[6].kind == 2 && groups[6].startKind == 0 && groups[6].pitchSpread == 0 && groups[6].baseNote == (60 << 8 | 130) && groups[6].envelope == kamata::assets::decodeEnvelopeWords(0x1234, 0xE0A5));
  CHECK(groups[7].priority == 0 && groups[7].kind == 0 && groups[7].pitchSpread == 0 && groups[7].sample == (core::SampleRef{0x38F, 1}));  // no record for the third tone
  std::vector<sim::SoundGroup> shifted(40);  // the offset 0x295490 is given for the second player's engine (0x1E): the tones are numbered from the first sound plus the offset
  CHECK(load::makeBankGroups(0x38F, source, shifted, 0x1E).ok());
  CHECK(std::memcmp(&shifted[5], &none, sizeof none) == 0 && shifted[35].priority == 3 && shifted[36].priority == 9 && shifted[35].sample == (core::SampleRef{0x38F, 4}));
  CHECK(!load::makeBankGroups(0x38F, source, std::span<sim::SoundGroup>(shifted).first(36), 0x1E).ok());  // the third tone, the sound 37, is past the table
  auto unreadSlot = source;
  unreadSlot.header.programs[1].slot = 2;  // at or past the header's count: the game never reads it
  CHECK(!load::makeBankGroups(0x38F, unreadSlot, groups).ok());
  auto pastTable = source;
  pastTable.table.firstSound = 11;
  const auto past = load::makeBankGroups(0x38F, pastTable, groups);
  CHECK(!past.ok() && past.error.find("past the table") != std::string::npos);
  auto pastLimit = source;
  pastLimit.table.firstSound = 0x400;
  std::vector<sim::SoundGroup> many(sim::kSoundGroupCount);
  CHECK(!load::makeBankGroups(0x38F, pastLimit, many).ok());
}

// The cars' engine banks (load/engine_bank_load.h): the rows of the executable's two tables, the row a car's model and class pick (clamped; moved down in mode 1 with the hub's word 4
// for the cars after the second), a bank asked once for the cars that share an engine, and the refusals. The entries are not made up here (the bank's own reader is
// `assets`'s): the reader of entries records which entry was asked for and fails, so the test sees which row was picked; that the banks read are the game's is
// `v1_load_check`'s.
void testEngineBanks() {
  constexpr std::uint32_t kPlayers = 0x311270, kOthers = 0x311978, kRows = 45, kRowBytes = 0x28;
  std::vector<std::uint8_t> bytes(kOthers + kRows * kRowBytes - kPlayers);
  const auto engineOf = [](std::uint32_t table, std::uint32_t model, std::uint32_t carClass) { return 1 + 50 * table + model * 3 + carClass; };
  for (std::uint32_t table = 0; table < 2; ++table) {
    for (std::uint32_t model = 0; model < 15; ++model) {
      for (std::uint32_t carClass = 0; carClass < 3; ++carClass) {
        const std::uint32_t at = (table == 0 ? kPlayers : kOthers) - kPlayers + (model * 3 + carClass) * kRowBytes, engine = engineOf(table, model, carClass);
        put(bytes, at, engine, 4);
        put(bytes, at + 4, 2000 + 2 * engine, 4);
        for (std::uint32_t n = 0; n < 8; ++n) put(bytes, at + 8 + 4 * n, 100 * engine + n, 4);
      }
    }
  }
  const auto withRow = [&](std::uint32_t table, std::uint32_t model, std::uint32_t carClass, std::uint32_t engine) {
    auto copy = bytes;
    put(copy, (table == 0 ? kPlayers : kOthers) - kPlayers + (model * 3 + carClass) * kRowBytes, engine, 4);
    return parsed(makeElf({SegmentSpec{kPlayers, copy}}));
  };
  const auto image = parsed(makeElf({SegmentSpec{kPlayers, bytes}}));
  const auto tables = load::readEngineSoundTables(image);
  CHECK(tables.ok());
  if (!tables.ok()) return;
  CHECK(tables.value.players[0][0].engine == 1 && tables.value.players[4][2].engine == static_cast<std::int32_t>(engineOf(0, 4, 2)) && tables.value.others[14][1].bank == static_cast<std::int32_t>(2000 + 2 * engineOf(1, 14, 1)));
  CHECK(tables.value.others[3][0].parameters[5] == static_cast<std::int32_t>(100 * engineOf(1, 3, 0) + 5));
  CHECK(!load::readEngineSoundTables(parsed(makeElf({SegmentSpec{kPlayers, std::vector<std::uint8_t>(64)}}))).ok());  // the tables are not in the image

  std::vector<std::uint32_t> asked;
  const load::EntryReader reader = [&](std::uint32_t entry) {
    asked.push_back(entry);
    return core::Outcome<std::vector<std::uint8_t>>::failure("no such entry");
  };
  const auto run = [&](const load::SoundLoadRequest& request, const assets::ExecutableImage& img) {
    asked.clear();
    sim::SoundData data;
    return load::loadEngineBanks(img, request, reader, data);
  };
  load::SoundLoadRequest request;
  CHECK(run(request, image).ok() && asked.empty());  // no car sounds: no bank is read
  request.engineCars[0] = {true, 4, 2};              // a player's car: the players' table
  CHECK(!run(request, image).ok() && asked.size() == 1 && asked[0] == 2000 + 2 * engineOf(0, 4, 2) + 1);
  request.engineCars[0] = {false, 4, 2};
  request.engineCars[3] = {true, 200, 9};  // another car: the model is taken as 14, the class as 2
  run(request, image);
  CHECK(asked.size() == 1 && asked[0] == 2000 + 2 * engineOf(1, 14, 2) + 1);
  request.engineCars[3] = {true, 8, 1};
  request.mode = kamata::core::RaceMode::Duel;
  request.difficulty = 4;  // the cars after the second: the model less 6 and the class 0
  run(request, image);
  CHECK(asked.size() == 1 && asked[0] == 2000 + 2 * engineOf(1, 2, 0) + 1);
  request.engineCars[1] = {true, 8, 1};  // a player's car is not moved
  run(request, image);
  CHECK(asked.size() == 1 && asked[0] == 2000 + 2 * engineOf(0, 8, 1) + 1);  // the first car that sounds is the second: it stops the load at its failing entry
  request.mode = kamata::core::RaceMode::GrandPrix;
  const auto refusedEngine = run(request, withRow(0, 8, 1, 0xFFFFFFFFu));
  CHECK(!refusedEngine.ok() && refusedEngine.error.find("engine -1") != std::string::npos);
  const auto tooMany = run(request, withRow(0, 8, 1, 100));
  CHECK(!tooMany.ok() && tooMany.error.find("engine 100") != std::string::npos);
}

// The bodies of the cars of a race (load/car_body_load.h) from synthetic specifications whose mass tells them apart: a player's from the record of its own, a
// computer car's from the class its slot names, the roles of the lists, and the refusals.
void testCarBodies() {
  auto data = std::make_unique<kamata::sim::SimData>();
  data->classCount = 15;
  for (std::size_t i = 0; i < kamata::sim::kSpecCount; ++i) data->specs[i].mass = 1000.0f + static_cast<float>(i), data->specs[i].wheelSize = 0.5f;
  for (kamata::sim::CarModel& model : data->carModels) model.travelFirst = model.travelSecond = 0.1f;
  data->lineUp[2] = {7, 9};
  load::GridEntries entries{};
  for (std::size_t n = 0; n < entries.size(); ++n) entries[n].model = static_cast<std::int32_t>(n);
  load::RaceSelection selection;
  selection.mode = kamata::core::RaceMode::GrandPrix;
  selection.carCount = 14;
  selection.playerCount = 1;
  selection.computerCars = 13;
  selection.players[0].manual = 1;
  CHECK(load::loadCarBodies(selection, entries, *data).ok());
  using kamata::sim::specRef;
  const auto& bodies = data->carBodies;
  CHECK(bodies[0].mass == 1000.0f + static_cast<float>(kamata::sim::kClassSpecCount) && bodies[0].manual == 1 && bodies[0].spec == specRef(kamata::sim::kClassSpecCount));
  CHECK(bodies[0].corneringTuning == bodies[0].spec && bodies[0].launchTuning == 0 && bodies[0].carClass == 0);
  CHECK(bodies[1].mass == 1000.0f && bodies[1].spec == specRef(0) && bodies[1].launchTuning == specRef(0) && bodies[1].carClass == 1);  // mode 0: the classes 0 to 12
  CHECK(bodies[3].mass == 1002.0f && bodies[3].player == 3 && bodies[3].carNumber == 3);
  CHECK(bodies[0].variant == 0 && bodies[0].playerFlag == 0 && bodies[1].variant == 0 && bodies[1].playerFlag == 1 && bodies[13].variant == 12 && bodies[13].playerFlag == 1);
  CHECK(bodies[1].catchUpLeadingLimit == 0);  // mode 0 does not take the line-up table
  // modes 1 and 5 take the limits of the class; mode 1 against course 4 has four opponents, the classes 4 to 7
  selection.mode = kamata::core::RaceMode::Duel;
  selection.classWord = 4;
  selection.carCount = 5;
  selection.computerCars = 4;
  *data = kamata::sim::SimData{};
  data->classCount = 15;
  for (std::size_t i = 0; i < kamata::sim::kSpecCount; ++i) data->specs[i].mass = 1000.0f + static_cast<float>(i), data->specs[i].wheelSize = 0.5f;
  data->lineUp[6] = {70, 90};
  CHECK(load::loadCarBodies(selection, entries, *data).ok());
  CHECK(bodies[3].spec == specRef(6) && bodies[3].catchUpLeadingLimit == 70 && bodies[3].catchUpTrailingLimit == 90 && bodies[3].mass == 1006.0f);
  // mode 6: two players (the second player's own specification), the classes (course word - 1) * 4 and up
  selection.mode = kamata::core::RaceMode::TwoPlayers;
  selection.classWord = 2;
  selection.playerCount = 2;
  selection.carCount = 6;
  selection.computerCars = 4;
  selection.players[1].manual = 0;
  *data = kamata::sim::SimData{};
  data->classCount = 15;
  for (std::size_t i = 0; i < kamata::sim::kSpecCount; ++i) data->specs[i].mass = 1000.0f + static_cast<float>(i), data->specs[i].wheelSize = 0.5f;
  CHECK(load::loadCarBodies(selection, entries, *data).ok());
  CHECK(bodies[1].spec == specRef(kamata::sim::kClassSpecCount + 1) && bodies[1].variant == 1 && bodies[1].playerFlag == 0);
  CHECK(bodies[2].spec == specRef(4) && bodies[5].spec == specRef(7) && bodies[2].playerFlag == 1 && bodies[2].variant == 0);
  // a class outside the table (course word 9 names the classes 32 and up) and counts the models were not loaded for are refused
  selection.classWord = 9;
  const kamata::core::Status outside = load::loadCarBodies(selection, entries, *data);
  CHECK(!outside.ok() && outside.error.find("class") != std::string::npos);
  selection.classWord = 2;
  selection.carCount = 3;
  const kamata::core::Status fewer = load::loadCarBodies(selection, entries, *data);
  CHECK(!fewer.ok() && fewer.error.find("models") != std::string::npos);
  selection.carCount = 6;
  // refusals: the hub names another number of players than the mode's line-up makes
  selection.mode = kamata::core::RaceMode::Duel;
  selection.classWord = 4;
  selection.carCount = 5;
  selection.computerCars = 4;
  selection.playerCount = 0;
  const kamata::core::Status refused = load::loadCarBodies(selection, entries, *data);
  CHECK(!refused.ok() && refused.error.find("players") != std::string::npos);
}

}  // namespace

int main() {
  testParseRefusals();
  testReads();
  testRefusedReads();
  testReleaseRows();
  testConstantsReadTheirAddresses();
  testShortExecutablesAreRefused();
  testEntryNumbers();
  testClassSpecifications();
  testPlayerSpecification();
  testMenuChoice();
  testSelection();
  testGridEntries();
  testPaired();
  testCarModel();
  testRaceTables();
  testRaceDataFailures();
  testSoundRanges();
  testSoundLevels();
  testCarSoundRecords();
  testCarSoundData();
  testBankGroups();
  testEngineBanks();
  testCarBodies();
  if (g_failures == 0) std::printf("load tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
