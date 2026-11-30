// What the loader makes from the executable's file against what the snapshot holds (docs/formats/EXECUTABLE.md 5 and SPECIFICATIONS.md 6).
//
// The snapshot is the game's memory at the first call of a race's tree; `sim_data_load.h` and `setup_data_load.h` read `SimData`'s tables from it
// through the addresses the thunks use. This check reads the same tables from the disc's `SLUS_200.02` through the loader's own addresses (src/load)
// and compares them bit by bit: `GameConstants` word by word (the byte offset of each difference is printed), the arctangent table and the pan
// weights, and that the release row's global pointer is the snapshot's. It then loads the class table and the players' specifications from the
// disc's archive (docs/formats/SPECIFICATIONS.md) and compares them with `loadData`'s. The time step (the loader takes it from the word the boot code
// copies it from) and the position scale are inside the `GameConstants` equality. The sound's tables, which the loader makes from the banks and the executable's code
// (K4 Q2, docs/behaviour/fields-sound.md 18), are compared in `checkSoundLoad`.
//
//   v1_load_check <tree.kotr> [--ticks N] [--forced-loads]      (--ticks is accepted and ignored: the executable's data is the same in every call; --forced-loads: the K6 recordings, whose load came
//                                                               after the attract loop's, compare the car bodies of the race's own cars only)
// The disc is named by KAMATA_DISC_FOLDER or KAMATA_DISC_CHD. Exit 0 all equal, 1 a difference, 2 an error, 3 a difference in the sound's tables (K4 Q2), 77 no snapshot file or no disc.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <iterator>
#include <span>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "assets/game_files.h"
#include "envelope_words.h"
#include "core/float_bits.h"
#include "load/car_sound_records.h"
#include "load/data_tables_load.h"
#include "load/engine_bank_load.h"
#include "assets/executable_image.h"
#include "load/game_constants_load.h"
#include "load/pad_data_load.h"
#include "load/race_data_load.h"
#include "load/sound_load.h"
#include "assets/r5_pack.h"
#include "assets/sound/sound_bank.h"
#include "core/library_random.h"
#include "sound_load_frame.h"
#include "load/specification_load.h"
#include "oracle_import/oracle_tree.h"
#include "disc_race_data.h"
#include "setup_data_load.h"
#include "sim_image.h"
#include "sim_data_load.h"
#include "tree_machine.h"
#include "sim/race_mode_rules.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
namespace sim = kamata::sim;
namespace load = kamata::load;
namespace assets = kamata::assets;

constexpr int kExitSkip = 77;
constexpr int kMostPrinted = 12;

static_assert(std::is_trivially_copyable_v<sim::GameConstants> && sizeof(sim::GameConstants) % sizeof(std::uint32_t) == 0,
              "GameConstants is compared as words: it must be words with no padding");

struct Tally {
  std::uint64_t compared = 0, differing = 0;
  void same(bool equal, const char* what, std::size_t where, std::uint32_t ours, std::uint32_t theirs) {
    ++compared;
    if (equal) return;
    if (differing++ < kMostPrinted) std::printf("DIFFERENT %s at %zu: the loader has 0x%08X, the snapshot 0x%08X\n", what, where, ours, theirs);
  }
};

// The pad driver's tables: the loader's against the snapshot's, every range, wheel entry and step of every vibration pattern.
void comparePadData(const assets::ExecutableImage& image, const sim::PadData& snapshot, Tally& t) {
  const auto loaded = load::loadPadData(image);
  if (!loaded.ok()) {
    std::printf("ERROR: the pad data: %s\n", loaded.error.c_str());
    t.same(false, "pad data", 0, 0, 1);
    return;
  }
  const sim::PadData& pad = loaded.value;
  for (std::size_t i = 0; i < pad.pressure.size(); ++i) {
    t.same(pad.pressure[i].lower == snapshot.pressure[i].lower && pad.pressure[i].upper == snapshot.pressure[i].upper, "pad pressure row", i, static_cast<std::uint32_t>(pad.pressure[i].upper), static_cast<std::uint32_t>(snapshot.pressure[i].upper));
    t.same(pad.steering[i].lower == snapshot.steering[i].lower && pad.steering[i].upper == snapshot.steering[i].upper, "pad steering row", i, static_cast<std::uint32_t>(pad.steering[i].upper), static_cast<std::uint32_t>(snapshot.steering[i].upper));
  }
  for (std::size_t i = 0; i < pad.wheelUpper.size(); ++i) t.same(pad.wheelUpper[i] == snapshot.wheelUpper[i], "pad wheel upper", i, static_cast<std::uint32_t>(pad.wheelUpper[i]), static_cast<std::uint32_t>(snapshot.wheelUpper[i]));
  for (std::size_t i = 0; i < pad.wheelLower.size(); ++i) t.same(pad.wheelLower[i] == snapshot.wheelLower[i], "pad wheel lower", i, static_cast<std::uint32_t>(pad.wheelLower[i]), static_cast<std::uint32_t>(snapshot.wheelLower[i]));
  for (std::size_t mode = 0; mode < pad.vibration.size(); ++mode) {
    t.same(pad.vibration[mode].size() == snapshot.vibration[mode].size(), "vibration pattern length", mode, static_cast<std::uint32_t>(pad.vibration[mode].size()), static_cast<std::uint32_t>(snapshot.vibration[mode].size()));
    for (std::size_t i = 0; i < pad.vibration[mode].size() && i < snapshot.vibration[mode].size(); ++i) {
      const sim::VibrationStep &a = pad.vibration[mode][i], &b = snapshot.vibration[mode][i];
      t.same(a.small == b.small && a.large == b.large && a.duration == b.duration, "vibration step", mode * 100 + i, static_cast<std::uint32_t>(a.duration), static_cast<std::uint32_t>(b.duration));
    }
  }
}

void compareConstants(const sim::GameConstants& loaded, const sim::GameConstants& snapshot, Tally& t) {
  for (std::size_t offset = 0; offset < sizeof(sim::GameConstants); offset += sizeof(std::uint32_t)) {
    std::uint32_t ours = 0, theirs = 0;
    std::memcpy(&ours, reinterpret_cast<const char*>(&loaded) + offset, sizeof ours);
    std::memcpy(&theirs, reinterpret_cast<const char*>(&snapshot) + offset, sizeof theirs);
    t.same(ours == theirs, "GameConstants byte offset", offset, ours, theirs);
  }
}

// The hub's words that pick the specifications (setup-and-seed.md 6.1; docs/formats/SPECIFICATIONS.md 2).
constexpr std::uint32_t kHub = kamata::v1::kSnapshotHub, kPlayerCount = kamata::v1::kSnapshotPlayerCount, kPlayerMenu = kamata::v1::kSnapshotPlayerMenu,
                        kPlayerMenuStride = kamata::v1::kSnapshotPlayerMenuStride;
using kamata::v1::selectionOf;
using kamata::v1::snapshotWord;
std::uint32_t wordAt(std::span<const std::uint8_t> ram, std::uint32_t address) { return snapshotWord(ram, address); }

// A record of floats and words, compared as words.
template <class Record>
void compareRecords(const Record& loaded, const Record& snapshot, const char* what, std::size_t index, Tally& t) {
  static_assert(std::is_trivially_copyable_v<Record> && sizeof(Record) % sizeof(std::uint32_t) == 0);
  for (std::size_t offset = 0; offset < sizeof(Record); offset += sizeof(std::uint32_t)) {
    std::uint32_t ours = 0, theirs = 0;
    std::memcpy(&ours, reinterpret_cast<const char*>(&loaded) + offset, sizeof ours);
    std::memcpy(&theirs, reinterpret_cast<const char*>(&snapshot) + offset, sizeof theirs);
    t.same(ours == theirs, what, index * 1000 + offset, ours, theirs);
  }
}

// The specifications the loader makes from the disc's entries against the snapshot's (`loadData`, with the handling scaled as the original does at the first car built).
bool checkSpecifications(const kamata::v1::TreeMachine& machine, assets::GameFiles& game, const assets::ExecutableImage& image, const sim::SimData& snapshot, Tally& t) {
  const auto ram = machine.ram();
  const load::ClassTableChoice choice{kamata::sim::checkedRaceMode(static_cast<std::int32_t>(wordAt(ram, kHub))), static_cast<std::int32_t>(wordAt(ram, kHub + 8)),
                                      static_cast<std::int32_t>(wordAt(ram, kHub + 0xC)), static_cast<std::int32_t>(wordAt(ram, kHub + 0x18))};
  const auto number = load::classTableEntry(image, choice);
  if (!number.ok()) {
    std::printf("ERROR: the class table of mode %d: %s\n", kamata::core::word(choice.mode), number.error.c_str());
    return false;
  }
  auto loaded = std::make_unique<sim::SimData>();
  if (number.value) {   // the time attack, free run and the two-player race without computer cars load no class table (docs/research/k6-modes.md 2): the image's is empty too
    const auto classEntry = game.archive().readUnpacked(*number.value);
    if (!classEntry.ok()) {
      std::printf("ERROR: %s\n", classEntry.error.c_str());
      return false;
    }
    const auto classes = load::loadClassSpecifications(classEntry.value);
    if (!classes.ok()) {
      std::printf("ERROR: %s\n", classes.error.c_str());
      return false;
    }
    for (std::size_t c = 0; c < classes.value.size(); ++c) load::placeSpecification(*loaded, c, classes.value[c]);
  }
  const std::uint32_t players = wordAt(ram, kPlayerCount);
  for (std::uint32_t p = 0; p < sim::kPlayerSpecCount && p < players; ++p) {
    const std::uint32_t menu = kPlayerMenu + p * kPlayerMenuStride;
    const auto entry = load::playerSpecEntry(image, {static_cast<std::int32_t>(wordAt(ram, menu)), static_cast<std::int32_t>(wordAt(ram, menu + 4))});
    const auto bytes = entry.ok() ? game.archive().readUnpacked(entry.value) : kamata::core::Outcome<std::vector<std::uint8_t>>::failure(entry.error);
    if (!bytes.ok()) {
      std::printf("ERROR: %s\n", bytes.error.c_str());
      return false;
    }
    const auto player = load::loadPlayerSpecification(bytes.value);
    if (!player.ok()) {
      std::printf("ERROR: %s\n", player.error.c_str());
      return false;
    }
    load::placeSpecification(*loaded, sim::kClassSpecCount + p, player.value);
  }
  for (std::size_t i = 0; i < sim::kSpecCount; ++i) {
    if (i >= sim::kClassSpecCount && i - sim::kClassSpecCount >= players) continue;  // a player that is not in the race has no specification
    compareRecords(loaded->specs[i], snapshot.specs[i], "specification", i, t);
    compareRecords(loaded->handlings[i], snapshot.handlings[i], "handling", i, t);
    compareRecords(loaded->engines[i], snapshot.engines[i], "engine data", i, t);
  }
  return true;
}

// The words of the hub the loader's choices come from, and the whole of `SimData` the loader makes for them, against the snapshot's: the tables the stages
// read (the course, the start line, the cars' models, the line-up and time-limit tables) and the cars' entries. `SoundData::entries` and `ranges` are not
// in the disc's files (EXECUTABLE.md 4) and are not compared.

template <class T>
void compareVectors(const std::vector<T>& loaded, const std::vector<T>& snapshot, const char* what, Tally& t) {
  static_assert(std::is_trivially_copyable_v<T>);
  t.same(loaded.size() == snapshot.size(), what, 0, static_cast<std::uint32_t>(loaded.size()), static_cast<std::uint32_t>(snapshot.size()));
  if (loaded.size() != snapshot.size()) return;
  for (std::size_t i = 0; i < loaded.size(); ++i) compareRecords(loaded[i], snapshot[i], what, i, t);
}

void checkCarSoundRecords(std::span<const std::uint8_t> ram, const load::RaceSelection& selection, const load::GridEntries& entries, Tally& t);

bool checkRaceData(const kamata::v1::TreeMachine& machine, assets::GameFiles& game, const assets::ExecutableImage& image, const sim::SimData& snapshot, bool forcedLoads, Tally& t) {   // forcedLoads: the recording's load was forced after an earlier one (`--forced-loads`)
  const auto ram = machine.ram();
  const load::RaceSelection selection = selectionOf(ram);
  const load::EntryReader readEntry = load::archiveEntryReader(game);
  const auto race = load::loadRaceData(game.release(), image, selection, readEntry);
  if (!race.ok()) {
    std::printf("ERROR: %s\n", race.error.c_str());
    return false;
  }
  const sim::SimData& loaded = *race.value.data;
  compareRecords(loaded.constants, snapshot.constants, "constants", 0, t);
  compareVectors(loaded.atanTable, snapshot.atanTable, "arctangent table", t);
  compareRecords(loaded.sound.pan, snapshot.sound.pan, "pan weights", 0, t);
  compareVectors(loaded.course.nodes, snapshot.course.nodes, "course node", t);
  compareVectors(loaded.course.segments, snapshot.course.segments, "course segment", t);
  compareVectors(loaded.course.lanes, snapshot.course.lanes, "course lane", t);
  compareVectors(loaded.course.flags, snapshot.course.flags, "course flag", t);
  t.same(loaded.course.ring == snapshot.course.ring, "course ring", 0, static_cast<std::uint32_t>(loaded.course.ring), static_cast<std::uint32_t>(snapshot.course.ring));
  compareRecords(loaded.startGrid, snapshot.startGrid, "start grid", 0, t);
  compareRecords(loaded.rules.zones, snapshot.rules.zones, "rule zones", 0, t);
  compareRecords(loaded.rules.zoneLimits, snapshot.rules.zoneLimits, "rule zone limits", 0, t);
  t.same(loaded.rules.finishRankLimit == snapshot.rules.finishRankLimit, "finish rank limit", 0, static_cast<std::uint32_t>(loaded.rules.finishRankLimit), static_cast<std::uint32_t>(snapshot.rules.finishRankLimit));
  for (std::int32_t n = 0; n < selection.carCount; ++n) compareRecords(loaded.carModels[static_cast<std::size_t>(n)], snapshot.carModels[static_cast<std::size_t>(n)], "car model", static_cast<std::size_t>(n), t);
  // The bodies of every slot of the pool, as the old recordings' loads leave them. A recording whose load was forced after an earlier load (`--forced-loads`: the K6 recordings, where the attract
  // loop's loads come first) keeps that load's bodies above the race's count, where the loader makes none: only the race's own cars are compared there.
  const std::size_t comparedBodies = forcedLoads ? std::min(loaded.carBodies.size(), static_cast<std::size_t>(selection.carCount)) : loaded.carBodies.size();
  for (std::size_t n = 0; n < comparedBodies; ++n) compareRecords(loaded.carBodies[n], snapshot.carBodies[n], "car body", n, t);
  compareRecords(loaded.lineUp, snapshot.lineUp, "line-up", 0, t);
  t.same(loaded.classCount == snapshot.classCount, "class count", 0, static_cast<std::uint32_t>(loaded.classCount), static_cast<std::uint32_t>(snapshot.classCount));
  t.same(loaded.timeLimitMinutes == snapshot.timeLimitMinutes, "time limit", 0, loaded.timeLimitMinutes, snapshot.timeLimitMinutes);
  // The extensions' table (0x2149E0): the first K6 recordings' forced loads bypassed 0x213C18, which stores its length, so their snapshots have none; the later ones (`k6-*-auto`) force it.
  if (!snapshot.rules.timeExtensions.empty())
    t.same(loaded.rules.timeExtensions == snapshot.rules.timeExtensions, "time extensions", 0, static_cast<std::uint32_t>(loaded.rules.timeExtensions.size()), static_cast<std::uint32_t>(snapshot.rules.timeExtensions.size()));
  const std::uint32_t players = static_cast<std::uint32_t>(selection.playerCount);
  for (std::size_t i = 0; i < sim::kSpecCount; ++i) {
    if (i >= sim::kClassSpecCount && i - sim::kClassSpecCount >= players) continue;
    compareRecords(loaded.specs[i], snapshot.specs[i], "specification", i, t);
    compareRecords(loaded.handlings[i], snapshot.handlings[i], "handling", i, t);
    compareRecords(loaded.engines[i], snapshot.engines[i], "engine data", i, t);
  }
  for (std::int32_t n = 0; n < selection.carCount; ++n) {
    const std::uint32_t at = kHub + 0x1A0 + 32 * static_cast<std::uint32_t>(n);
    const load::CarEntry& entry = race.value.entries[static_cast<std::size_t>(n)];
    const std::int32_t expected[5] = {entry.model, entry.bodyVariant, entry.partSet, entry.number, entry.colour};
    const std::uint32_t offsets[5] = {0, 4, 8, 0xC, 0x10};
    for (int k = 0; k < 5; ++k) t.same(static_cast<std::uint32_t>(expected[k]) == wordAt(ram, at + offsets[k]), "car entry", static_cast<std::size_t>(n) * 8 + static_cast<std::size_t>(k), static_cast<std::uint32_t>(expected[k]), wordAt(ram, at + offsets[k]));
  }
  checkCarSoundRecords(ram, selection, race.value.entries, t);
  return true;
}

// K4 Q2: the sound tables the loader makes (`load::loadSoundData`) against the snapshot's: the ranges, the table of sounds and the groups of the banks it loads. The snapshot's
// groups name a sample by its address in the sound processor's memory and its entries a clip by its address; the loader's are references, so those two words are checked by
// layout (below). The frame the loader started at is not in the snapshot: it is found from the generator's state at the first call (see `findLoadFrame`).

// K4 Q3: the cars' engines. The rows of the executable's two tables, the block that holds each loaded engine, and every field of each block's two sets of 16 records (the tone,
// the note and span, the seven marks, the 24 points of each curve) and its first sound's number, against the snapshot's memory.
constexpr std::uint32_t kCarSoundRecords = 0x1E36820, kCarSoundRecordBytes = 0x90, kEngineRows[2] = {0x311270, 0x311978}, kEngineRowBytes = 0x28, kRangeSelector = 0x1E36810;

// K4 Q3 (D690): the bytes +0 to +2 of the 20 cars' sound records and the range selector, which `load::carSoundRecordsOf` makes from the selection and the line-up (the game's 0x217528),
// as the loader's own clamps leave them (`load::loadedCarSound`), against the snapshot's memory at the first call.
void checkCarSoundRecords(std::span<const std::uint8_t> ram, const load::RaceSelection& selection, const load::GridEntries& entries, Tally& t) {
  const auto records = load::carSoundRecordsOf(selection, entries);
  if (!records.ok()) {
    std::printf("ERROR: %s\n", records.error.c_str());
    t.same(false, "car sound records", 0, 0, 1);
    return;
  }
  load::SoundLoadRequest asked;
  asked.mode = selection.mode;
  asked.difficulty = static_cast<std::int32_t>(wordAt(ram, kHub + 8));
  for (std::size_t car = 0; car < records.value.cars.size(); ++car) {
    const load::EngineCarSound built = load::loadedCarSound(car, records.value.cars[car], asked);
    const std::uint32_t record = kCarSoundRecords + static_cast<std::uint32_t>(car) * kCarSoundRecordBytes;
    t.same((built.active ? 1u : 0u) == (ram[record] != 0 ? 1u : 0u), "car sound active", car, built.active ? 1u : 0u, ram[record]);
    t.same(built.model == ram[record + 1], "car sound model", car, built.model, ram[record + 1]);
    t.same(built.carClass == ram[record + 2], "car sound class", car, built.carClass, ram[record + 2]);
  }
  t.same(records.value.rangeSelector == ram[kRangeSelector], "sound range selector", 0, records.value.rangeSelector, ram[kRangeSelector]);
  std::printf("car sound records:");
  for (const load::EngineCarSound& c : records.value.cars) std::printf(" %d,%d,%d", c.active ? 1 : 0, c.model, c.carClass);
  std::printf(" (selector %d)\n", records.value.rangeSelector);
}
constexpr std::uint32_t kEngineBlocks = 0x1D7C380, kEngineBlockBytes = 0x1840, kEngineBlockOf = 0x1D9A880, kEngineRecords = 0x10, kEngineSetBytes = 0x840, kEngineRecordBytes = 0x84;

std::uint32_t halfAt(std::span<const std::uint8_t> ram, std::uint32_t address) { return std::uint32_t{ram[address]} | std::uint32_t{ram[address + 1]} << 8; }

void checkEngineRecord(std::span<const std::uint8_t> ram, std::uint32_t at, const sim::EngineLayer& layer, std::size_t where, Tally& t) {
  const auto half = [&](std::uint32_t offset) { return halfAt(ram, at + offset); };
  t.same(layer.tone == static_cast<std::int32_t>(wordAt(ram, at)), "engine tone", where, static_cast<std::uint32_t>(layer.tone), wordAt(ram, at));
  t.same(static_cast<std::uint16_t>(layer.curves.pitchNote) == half(8), "engine pitch note", where, static_cast<std::uint16_t>(layer.curves.pitchNote), half(8));
  t.same(static_cast<std::uint16_t>(layer.curves.pitchSpan) == half(0xA), "engine pitch span", where, static_cast<std::uint16_t>(layer.curves.pitchSpan), half(0xA));
  const std::uint16_t marks[7] = {static_cast<std::uint16_t>(layer.followsSpeed), static_cast<std::uint16_t>(layer.startChance), static_cast<std::uint16_t>(layer.width),
                                  static_cast<std::uint16_t>(layer.lowAt), static_cast<std::uint16_t>(layer.highAt), layer.mixWeight, layer.fadeWeight};
  for (std::uint32_t k = 0; k < 7; ++k) t.same(marks[k] == half(0xC + 2 * k), "engine mark", where * 8 + k, marks[k], half(0xC + 2 * k));
  const kamata::sim::EngineCurve* curves[2] = {&layer.curves.pitch, &layer.curves.volume};
  for (std::uint32_t c = 0; c < 2; ++c) {
    for (std::uint32_t i = 0; i < kamata::sim::kEngineCurvePoints; ++i) {
      const std::uint32_t base = 0x1A + 0x30 * c + 2 * i;
      t.same(static_cast<std::uint16_t>(curves[c]->revs[i]) == half(base), "engine curve revs", where * 24 + c * 12 + i, static_cast<std::uint16_t>(curves[c]->revs[i]), half(base));
      t.same(static_cast<std::uint16_t>(curves[c]->values[i]) == half(base + 0x18), "engine curve value", where * 24 + c * 12 + i, static_cast<std::uint16_t>(curves[c]->values[i]), half(base + 0x18));
    }
  }
}

void checkEngineLoad(std::span<const std::uint8_t> ram, const sim::SoundData& sound, Tally& t) {
  for (std::uint32_t table = 0; table < 2; ++table) {
    const sim::EngineSoundTables::Rows& rows = table == 0 ? sound.engineSounds.players : sound.engineSounds.others;
    for (std::uint32_t row = 0; row < sim::kEngineModels * sim::kEngineClasses; ++row) {
      const sim::EngineSoundRow& ours = rows[row / sim::kEngineClasses][row % sim::kEngineClasses];
      const std::uint32_t at = kEngineRows[table] + row * kEngineRowBytes;
      t.same(ours.engine == static_cast<std::int32_t>(wordAt(ram, at)) && ours.bank == static_cast<std::int32_t>(wordAt(ram, at + 4)), "engine row", table * 45 + row, static_cast<std::uint32_t>(ours.engine), wordAt(ram, at));
      for (std::uint32_t n = 0; n < sim::kEngineRowParameters; ++n) t.same(ours.parameters[n] == static_cast<std::int32_t>(wordAt(ram, at + 8 + 4 * n)), "engine row number", (table * 45 + row) * 8 + n, static_cast<std::uint32_t>(ours.parameters[n]), wordAt(ram, at + 8 + 4 * n));
    }
  }
  std::size_t engines = 0;
  for (std::uint32_t number = 0; number < sim::kEngineNumbers; ++number) {
    const std::int16_t theirs = static_cast<std::int16_t>(halfAt(ram, kEngineBlockOf + 2 * number));
    t.same(sound.engineBankOf[number] == theirs, "block of an engine", number, static_cast<std::uint16_t>(sound.engineBankOf[number]), static_cast<std::uint16_t>(theirs));
    if (sound.engineBankOf[number] < 0) continue;
    ++engines;
    const sim::EngineBank& bank = sound.engineBanks[static_cast<std::size_t>(sound.engineBankOf[number])];
    const std::uint32_t block = kEngineBlocks + static_cast<std::uint32_t>(sound.engineBankOf[number]) * kEngineBlockBytes;
    t.same(bank.firstGroup == static_cast<std::int32_t>(wordAt(ram, block + 0x1800)), "engine bank's first sound", number, static_cast<std::uint32_t>(bank.firstGroup), wordAt(ram, block + 0x1800));
    for (std::size_t set = 0; set < sim::kEngineSets; ++set)
      for (std::size_t part = 0; part < sim::kEngineParts; ++part)
        checkEngineRecord(ram, block + kEngineRecords + static_cast<std::uint32_t>(set) * kEngineSetBytes + static_cast<std::uint32_t>(part) * kEngineRecordBytes, bank.layers[set][part], (number * 2 + set) * 16 + part, t);
  }
  std::printf("engines: %zu loaded in %zu blocks, every row of the two tables and every record compared\n", engines, sound.engineBanks.size());
}

bool checkSoundLoad(const kamata::v1::TreeMachine& machine, assets::GameFiles& game, const assets::ExecutableImage& image, const sim::SimData& snapshot, const sim::SimState& recorded, Tally& t) {
  const auto ram = machine.ram();
  const load::RaceSelection selection = selectionOf(ram);
  load::SoundLoadRequest request;
  request.mode = selection.mode;
  request.courseSub = selection.courseSub;
  request.rampWord = static_cast<std::int32_t>(wordAt(ram, 0x1DC0044));
  for (std::size_t car = 0; car < request.engineCars.size(); ++car) {  // the cars' sound records: the bytes the engines' rows are picked by
    const std::uint32_t record = kCarSoundRecords + static_cast<std::uint32_t>(car) * kCarSoundRecordBytes;
    request.engineCars[car] = {ram[record] != 0, ram[record + 1], ram[record + 2]};
  }
  request.difficulty = static_cast<std::int32_t>(wordAt(ram, kHub + 8));
  request.rangeSelector = ram[kRangeSelector];
  std::printf("CARS");
  for (const auto& c : request.engineCars) std::printf(" %d,%d,%d", c.active ? 1 : 0, c.model, c.carClass);
  std::printf(" HUB %d MODE %d\n", request.difficulty, request.mode);
  unsigned draws = 0;
  if (!kamata::v1::findLoadFrame(recorded.libraryRandom, recorded.words.frameWord, request.frameWord, draws)) {
    std::printf("ERROR: no frame word seeds the generator to the first call's state\n");
    return false;
  }
  const unsigned loaderDraws = selection.mode == kamata::core::RaceMode::Demo ? 0 : static_cast<unsigned>(sim::kClipDrawCount);
  std::printf("the sound loader started at frame %u; the generator at the first call (frame %u) is %u draws after its seed: the loader's %u and %u others\n", request.frameWord, recorded.words.frameWord,
              draws, loaderDraws, draws - loaderDraws);
  t.same(draws >= loaderDraws, "draws after the loader's seed", 0, draws, loaderDraws);
  const load::EntryReader readEntry = load::archiveEntryReader(game);
  const auto made = load::loadSoundData(image, request, readEntry);
  if (!made.ok()) {
    std::printf("ERROR: the sound loader: %s\n", made.error.c_str());
    return false;
  }
  const sim::SoundData& sound = made.value;

  // The ranges, every pair.
  for (std::size_t i = 0; i < sound.ranges.size(); ++i) {
    t.same(sound.ranges[i].first == snapshot.sound.ranges[i].first, "range first", i, static_cast<std::uint32_t>(sound.ranges[i].first), static_cast<std::uint32_t>(snapshot.sound.ranges[i].first));
    t.same(sound.ranges[i].second == snapshot.sound.ranges[i].second, "range second", i, static_cast<std::uint32_t>(sound.ranges[i].second), static_cast<std::uint32_t>(snapshot.sound.ranges[i].second));
  }

  // The table of sounds: all 912 records, the clips' words by layout.
  t.same(sound.entries.size() == snapshot.sound.entries.size(), "table of sounds size", 0, static_cast<std::uint32_t>(sound.entries.size()), static_cast<std::uint32_t>(snapshot.sound.entries.size()));
  std::uint32_t pageSum = 0;
  // Only the first 15 records are the table of sounds: the rest of the gap before the ranges holds other words of the game (records 92 and 93 are not zero in the snapshot), which
  // the loader leaves zero (no id the tree asks for names them).
  for (std::size_t i = 0; i < sound.entries.size() && i < snapshot.sound.entries.size(); ++i) {
    const sim::SoundEntry& ours = sound.entries[i];
    const sim::SoundEntry& theirs = snapshot.sound.entries[i];
    if (i >= 15) {
      t.same(ours.firstWord == 0 && ours.secondWord == 0 && ours.uncuttable == 0 && ours.ageLimit == 0 && ours.waitLimit == 0, "entry past the clips", i, ours.secondWord, 0);
      continue;
    }
    t.same(ours.secondWord == theirs.secondWord, "entry pages", i, ours.secondWord, theirs.secondWord);
    t.same(ours.uncuttable == theirs.uncuttable, "entry uncuttable word", i, ours.uncuttable, theirs.uncuttable);
    t.same(ours.ageLimit == theirs.ageLimit, "entry age limit", i, static_cast<std::uint32_t>(ours.ageLimit), static_cast<std::uint32_t>(theirs.ageLimit));
    t.same(ours.waitLimit == theirs.waitLimit, "entry wait limit", i, static_cast<std::uint32_t>(ours.waitLimit), static_cast<std::uint32_t>(theirs.waitLimit));
    pageSum += ours.secondWord;
  }
  if (selection.mode != kamata::core::RaceMode::Demo) {
    // The clips lie in the sound memory as the loader of the game puts them: the pack of four first, the other clips after it one behind the other in the order of the ids that
    // are not packed, each as long as its sectors; the packed clips at their sections' places in the pack.
    const auto packBytes = game.archive().readUnpacked(0x448);
    if (!packBytes.ok()) return false;
    const auto section = [&](std::uint32_t k) { return static_cast<std::uint32_t>(assets::r5PackSection(packBytes.value, k).value.data() - packBytes.value.data()); };
    const std::uint32_t base = snapshot.sound.entries[1].firstWord - section(0);
    const auto sectors = [&](std::uint32_t entry) { return game.archive().entry(entry).value.sectorCount; };
    std::uint32_t cursor = base + sectors(0x448) * 2048;
    for (std::size_t s = 0; s < 15; ++s) {
      const sim::ClipSource& clip = sound.clips[sound.entries[s].firstWord];
      std::uint32_t expected = cursor;
      if (clip.section != sim::kWholeEntry) {
        expected = base + section(clip.section);
      } else {
        cursor += sound.entries[s].secondWord * 256;
      }
      t.same(snapshot.sound.entries[s].firstWord == expected, "clip place", s, expected, snapshot.sound.entries[s].firstWord);
      t.same(clip.section == sim::kWholeEntry ? sectors(clip.entry) * 8 == sound.entries[s].secondWord : true, "clip length", s, sectors(clip.entry) * 8, sound.entries[s].secondWord);
    }
  }

  // The groups: the loader's records against the snapshot's. A group the loader made is checked in every field but the sample, which is checked by its place in its bank: the
  // snapshot's address less the offset of the sample in the bank's samples is one number for all the groups of a bank, and a different one for each bank.
  std::map<std::uint32_t, std::uint32_t> bankBase;  // the bank -> the address its first sample lies at, modulo 2^20
  std::map<std::uint32_t, std::vector<std::uint32_t>> bankOffsets;
  // The game's table of groups holds 1,024 (the loader stops past 0x3FF); the state's table keeps 1,387 records, and the 363 after the game's lie at 0x1D79B70 to 0x1D7BD78, words of other
  // things (a writer not found) that no sound number reaches. They are not compared as groups.
  constexpr std::size_t kGroupsOfTheGame = 1024;
  std::size_t made_groups = 0, other_groups = 0, over_blocks = 0;
  std::vector<std::size_t> missing;
  for (std::size_t g = 0; g < sound.groups.size() && g < recorded.sound.groups.size(); ++g) {
    const sim::SoundGroup& ours = sound.groups[g];
    const sim::SoundGroup& theirs = recorded.sound.groups[g];
    static const sim::SoundGroup kNone{};
    if (std::memcmp(&ours, &kNone, sizeof ours) == 0) {
      if (std::memcmp(&theirs, &kNone, sizeof theirs) != 0) {  // made by a bank this loader does not load
        if (g < kGroupsOfTheGame) {
          ++other_groups;
          missing.push_back(g);
        } else {
          ++over_blocks;
        }
      }
      continue;
    }
    ++made_groups;
    t.same(ours.priority == theirs.priority, "group priority", g, ours.priority, theirs.priority);
    t.same(ours.kind == theirs.kind, "group kind", g, ours.kind, theirs.kind);
    t.same(ours.startKind == theirs.startKind, "group start kind", g, ours.startKind, theirs.startKind);
    t.same(ours.pitchSpread == theirs.pitchSpread, "group pitch spread", g, ours.pitchSpread, theirs.pitchSpread);
    t.same(ours.basePitch == theirs.basePitch, "group base pitch", g, ours.basePitch, theirs.basePitch);
    t.same(ours.volume == theirs.volume, "group volume", g, ours.volume, theirs.volume);
    t.same(ours.baseNote == theirs.baseNote, "group base note", g, ours.baseNote, theirs.baseNote);
    const auto wordsOf = [](const kamata::core::SoundEnvelope& e) {  // the envelope as the game's words, for the message
      const kamata::v1::EnvelopeWords w = kamata::v1::encodeEnvelopeWords(e);
      return std::uint32_t{w.first} << 16 | w.second;
    };
    t.same(ours.envelope == theirs.envelope, "group envelope (words)", g, wordsOf(ours.envelope), wordsOf(theirs.envelope));
    // The snapshot's sample is the address the game's driver gave the sample (D614): `bank` the low half, `sample` the high half.
    const std::uint32_t address = std::uint32_t{theirs.sample.bank} | std::uint32_t{theirs.sample.sample} << 16;
    auto& offsets = bankOffsets[ours.sample.bank];
    if (offsets.empty()) {
      const auto pack = game.archive().readUnpacked(ours.sample.bank);
      const auto parsed = pack.ok() ? assets::readSoundBankEntry(pack.value) : kamata::core::Outcome<assets::SoundBankEntry>::failure(pack.error);
      if (!parsed.ok()) {
        std::printf("ERROR: the bank %u: %s\n", static_cast<unsigned>(ours.sample.bank), parsed.error.c_str());
        return false;
      }
      std::uint32_t at = 0;
      for (const std::uint32_t bytes : parsed.value.header.sampleBytes) {
        offsets.push_back(at);
        at += bytes;
      }
    }
    if (ours.sample.sample >= offsets.size()) {
      t.same(false, "group sample index", g, ours.sample.sample, static_cast<std::uint32_t>(offsets.size()));
      continue;
    }
    const std::uint32_t base = (address - offsets[ours.sample.sample]) & 0xFFFFF;
    const auto known = bankBase.emplace(ours.sample.bank, base);
    t.same(known.first->second == base, "group sample's place in its bank", g, known.first->second, base);
  }
  std::printf("sound groups: %zu made by the loader and compared; %zu of the snapshot's below 1024 are made by banks it does not load (boot banks:", made_groups, other_groups);
  for (std::size_t i = 0; i < missing.size(); ++i) std::printf("%s%zu", i == 0 || missing[i] != missing[i - 1] + 1 ? " " : "-", missing[i]);
  std::printf("), %zu records past 1023 hold other words (0x1D79B70 to 0x1D7BD78)\n", over_blocks);
  checkEngineLoad(ram, sound, t);
  std::printf("sound tables: %zu banks, %zu entries, %u pages of clips\n", bankBase.size(), sound.entries.size(), pageSum);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_load_check <tree.kotr> [--ticks N] [--forced-loads]\n");
    return 2;
  }
  bool forcedLoads = false;
  for (int i = 2; i < argc; ++i)
    if (std::strcmp(argv[i], "--forced-loads") == 0) forcedLoads = true;
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::printf("SKIP: no snapshot file at %s\n", argv[1]);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  TreeRecord record;
  while (reader.next(record) && record.kind != TreeRecordKind::Entry) {
  }
  const char* why = nullptr;
  if (!reader.ok() || !machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
    std::printf("ERROR: no entry record in %s (%s)\n", argv[1], why ? why : reader.error().c_str());
    return 2;
  }
  auto snapshot = std::make_unique<sim::SimData>();
  std::uint32_t snapshotGp = 0;
  std::vector<std::string> loaderErrors;
  auto snapshotSpecs = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
  if (!loaderErrors.empty()) {
    std::printf("ERROR: the snapshot's specifications: %s\n", loaderErrors.front().c_str());
    return 2;
  }
  machine.withCall([&](kamata::v1::Call& call) {
    kamata::v1::loadTables(call, *snapshot);
    kamata::v1::loadSetupData(call, *snapshot);
    snapshotGp = call.globalPointer();
  });

  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  const assets::LoaderRelease& row = game.value->release().loader;
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }

  Tally tally;
  tally.same(row.globalPointer == snapshotGp, "global pointer", 0, row.globalPointer, snapshotGp);
  const auto constants = load::loadGameConstants(image.value, row);
  const auto atan = load::loadAtanTable(image.value);
  const auto pan = load::loadPanWeights(image.value);
  for (const std::string* error : {&constants.error, &atan.error, &pan.error}) {
    if (!error->empty()) {
      std::printf("ERROR: %s\n", error->c_str());
      return 2;
    }
  }
  compareConstants(constants.value, snapshot->constants, tally);
  tally.same(atan.value.size() == snapshot->atanTable.size(), "arctangent table size", 0, static_cast<std::uint32_t>(atan.value.size()),
             static_cast<std::uint32_t>(snapshot->atanTable.size()));
  for (std::size_t i = 0; i < atan.value.size() && i < snapshot->atanTable.size(); ++i) {
    tally.same(kamata::core::floatToBits(atan.value[i]) == kamata::core::floatToBits(snapshot->atanTable[i]), "arctangent entry", i,
               kamata::core::floatToBits(atan.value[i]), kamata::core::floatToBits(snapshot->atanTable[i]));
  }
  for (std::size_t i = 0; i < pan.value.size(); ++i) tally.same(pan.value[i] == snapshot->sound.pan[i], "pan weight", i, pan.value[i], snapshot->sound.pan[i]);
  comparePadData(image.value, snapshot->pad, tally);
  snapshot->specs = snapshotSpecs->specs;  // the snapshot's SimData: its tables, its constants and the specifications of `loadData`
  snapshot->handlings = snapshotSpecs->handlings;
  snapshot->engines = snapshotSpecs->engines;
  snapshot->carBodies = snapshotSpecs->carBodies;
  if (!checkSpecifications(machine, *game.value, image.value, *snapshot, tally)) return 2;
  if (!checkRaceData(machine, *game.value, image.value, *snapshot, forcedLoads, tally)) return 2;
  const auto recordedState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
  Tally soundTally;  // the sound's tables apart: the other checks' differences must not hide one of these (exit 3)
  if (!checkSoundLoad(machine, *game.value, image.value, *snapshot, *recordedState, soundTally)) return 2;
  std::printf("sound tables: %llu words compared, %llu differ\n", static_cast<unsigned long long>(soundTally.compared), static_cast<unsigned long long>(soundTally.differing));
  if (soundTally.differing != 0) return 3;
  std::printf("%s: %llu words compared, %llu differ\n", argv[1], static_cast<unsigned long long>(tally.compared), static_cast<unsigned long long>(tally.differing));
  return tally.differing == 0 ? 0 : 1;
}
