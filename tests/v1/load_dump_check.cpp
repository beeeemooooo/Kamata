// What the loader makes from the disc against the game's own post-load memory of the oracle's 30 loads (K2 gate, docs/K2_PLAN.md section 2, check 3).
//
// Each dump folder of the oracle (`<loads>/k00-f0`, ..., docs/research/k2-oracle-dumps.md section 3) holds the memory the game's loader (`0x217678`) left for a
// forced course group, sub, direction and list of cars: the bump heap, the second pool and the changed fixed pages (the hub, the car tables, the global-pointer
// block). This check builds a memory of the executable's file bytes and those pages and nothing else (a snapshot gives only the registers, for the global
// pointer), reads `SimData`'s tables from it through the readers the snapshot checks use (`sim_data_load.h`, `setup_data_load.h`, `sim_image.h`), and compares
// them word by word with what `load::loadRaceData` makes from the disc for the hub words the dump holds. The cars' models are made from the car entries the
// oracle forced (hub +0x1A0), not from the loader's grid order; the entries' number and colour words, which the oracle does not force, are compared with
// `gridEntries`'.
//
// Not compared, and why (the report says so too): the entries' model, body variant and part set (forced by the oracle: they would test the oracle),
// `SoundData::entries` and `ranges` (not in the disc's files), the line-up and time-limit tables (the race mode loads none), and everything the game writes
// after the loader returns. Both sides scale a handling with `sim::scaleHandling`, so the scale itself stays proven by `v1_load`.
//
//   v1_load_dump_check <tree.kotr> [--only TAG...] [--ticks N]      (--ticks is accepted and ignored, as in v1_load_check)
// The disc is named by KAMATA_DISC_FOLDER or KAMATA_DISC_CHD and the dumps' folder by KAMATA_ORACLE_LOADS (the oracle's `k2-load` folder; without it the check is skipped).
// Exit 0 all equal, 1 a difference, 2 an error, 77 no snapshot, no disc or no dumps.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#include "assets/game_files.h"
#include "core/float_bits.h"
#include "load/car_model_load.h"
#include "assets/executable_image.h"
#include "load/race_data_load.h"
#include "load/specification_load.h"
#include "oracle_import/oracle_tree.h"
#include "disc_race_data.h"
#include "setup_data_load.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
namespace sim = kamata::sim;
namespace load = kamata::load;
namespace assets = kamata::assets;
namespace fs = std::filesystem;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kPageBytes = 0x1000, kPool2Start = 0x100000;
constexpr std::uint32_t kExecutableStart = 0x200000, kExecutableFileBytes = 0x134A64;  // the one loadable segment of SLUS_200.02 (docs/formats/EXECUTABLE.md)

// ---- what a dump says -------------------------------------------------------------------------------------------------------------------------------

std::vector<std::uint8_t> readFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// `key=value` lines of load.txt.
std::map<std::string, std::string> readKeyValues(const fs::path& path) {
  std::map<std::string, std::string> out;
  std::ifstream in(path);
  for (std::string line; std::getline(in, line);) {
    const auto eq = line.find('=');
    if (eq != std::string::npos) out[line.substr(0, eq)] = line.substr(eq + 1);
  }
  return out;
}

// Lays a dump's pages over `ram`: the heap at its start, the second pool at 0x100000, the changed fixed pages at their addresses. Says what it did not find.
bool applyDump(const fs::path& dir, std::span<std::uint8_t> ram, std::map<std::string, std::string>& plan, std::string& why) {
  plan = readKeyValues(dir / "load.txt");
  if (!plan.count("heap_start")) {
    why = "no heap_start in load.txt";
    return false;
  }
  const auto place = [&](std::uint32_t at, const std::vector<std::uint8_t>& bytes, const char* what) {
    if (bytes.empty() || at + bytes.size() > ram.size()) {
      why = std::string(what) + " is empty or does not fit the memory";
      return false;
    }
    std::memcpy(ram.data() + at, bytes.data(), bytes.size());
    return true;
  };
  if (!place(static_cast<std::uint32_t>(std::stoul(plan["heap_start"], nullptr, 16)), readFile(dir / "heapA.bin"), "heapA.bin")) return false;
  if (!place(kPool2Start, readFile(dir / "pool2.bin"), "pool2.bin")) return false;
  const std::vector<std::uint8_t> fixed = readFile(dir / "fixed.bin");
  std::ifstream pages(dir / "fixed.tsv");
  std::string header;
  std::getline(pages, header);
  std::string page, offset;
  while (pages >> page >> offset) {
    const std::uint32_t at = static_cast<std::uint32_t>(std::stoul(page, nullptr, 16)), from = static_cast<std::uint32_t>(std::stoul(offset));
    if (from + kPageBytes > fixed.size() || at + kPageBytes > ram.size()) {
      why = "a page of fixed.tsv is outside its file or the memory";
      return false;
    }
    std::memcpy(ram.data() + at, fixed.data() + from, kPageBytes);
  }
  return true;
}

// ---- the comparison ---------------------------------------------------------------------------------------------------------------------------------

struct TableTally {
  std::uint64_t compared = 0, differing = 0;
  std::string first;  // the first divergence, as a line
};

struct DumpTally {
  std::map<std::string, TableTally> tables;
  std::map<std::string, std::set<std::int64_t>> seen;  // what the dump exercised, by kind (a course and direction, a class table entry, a car model ...)
  void saw(const std::string& kind, std::int64_t value) { seen[kind].insert(value); }
  // `index` names the element (a node, a slot ...), `offset` the byte inside it.
  void word(const std::string& table, std::size_t index, std::size_t offset, std::uint32_t ours, std::uint32_t theirs) {
    TableTally& t = tables[table];
    ++t.compared;
    if (ours == theirs) return;
    if (t.differing++ == 0) {
      float a, b;
      std::memcpy(&a, &ours, 4);
      std::memcpy(&b, &theirs, 4);
      char line[256];
      std::snprintf(line, sizeof line, "element %zu, byte %zu: the loader 0x%08X (%g), the dump 0x%08X (%g), delta as floats %g", index, offset, ours, a, theirs, b, double(a) - double(b));
      t.first = line;
    }
  }
};

template <class Record>
void compareRecord(DumpTally& d, const std::string& table, std::size_t index, const Record& loaded, const Record& dump) {
  static_assert(std::is_trivially_copyable_v<Record> && sizeof(Record) % sizeof(std::uint32_t) == 0);
  for (std::size_t offset = 0; offset < sizeof(Record); offset += sizeof(std::uint32_t)) {
    std::uint32_t ours = 0, theirs = 0;
    std::memcpy(&ours, reinterpret_cast<const char*>(&loaded) + offset, 4);
    std::memcpy(&theirs, reinterpret_cast<const char*>(&dump) + offset, 4);
    d.word(table, index, offset, ours, theirs);
  }
}

template <class T>
void compareVector(DumpTally& d, const std::string& table, const std::vector<T>& loaded, const std::vector<T>& dump) {
  d.word(table + " count", 0, 0, static_cast<std::uint32_t>(loaded.size()), static_cast<std::uint32_t>(dump.size()));
  if (loaded.size() != dump.size()) return;
  for (std::size_t i = 0; i < loaded.size(); ++i) {
    if constexpr (std::is_arithmetic_v<T>) {
      std::uint32_t ours = 0, theirs = 0;
      std::memcpy(&ours, &loaded[i], sizeof(T));
      std::memcpy(&theirs, &dump[i], sizeof(T));
      d.word(table, i, 0, ours, theirs);
    } else {
      compareRecord(d, table, i, loaded[i], dump[i]);
    }
  }
}

// The base: a race's snapshot, loaded over and over into the machine before a dump is laid on it.
struct Base {
  TreeReader reader;
  std::vector<std::uint8_t> registers;
};

bool openBase(const char* path, std::unique_ptr<Base>& base, std::string& why) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    why = "no snapshot file";
    return false;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    why = opened.error;
    return false;
  }
  base = std::make_unique<Base>(Base{std::move(opened.value), {}});
  TreeRecord record;
  while (base->reader.next(record) && record.kind != TreeRecordKind::Entry) {
  }
  if (!base->reader.ok()) {
    why = base->reader.error();
    return false;
  }
  base->registers.assign(record.registers.begin(), record.registers.end());
  return true;
}

struct Context {
  assets::GameFiles* game;
  const assets::ExecutableImage* image;
  const assets::GeometryRelease* cars;
};

// One dump: returns 0 when every table compared equal, 1 a difference, 2 an error.
int checkDump(const fs::path& dir, Base& base, const Context& context, DumpTally& d, std::string& error) {
  kamata::v1::TreeMachine machine;
  const char* why = nullptr;
  if (!machine.loadEntry(base.reader.ram(), base.reader.scratchpad(), base.registers, &why)) {
    error = std::string("the base snapshot does not load: ") + (why ? why : "?");
    return 2;
  }
  std::map<std::string, std::string> plan;
  // The memory is the executable's file bytes and the dump's pages and nothing else: the snapshot supplies only the registers (the global pointer).
  std::span<std::uint8_t> ram = machine.mutableRam();
  std::fill(ram.begin(), ram.end(), std::uint8_t{0});
  const auto executable = context.image->bytesAt(kExecutableStart, kExecutableFileBytes);
  if (executable.empty()) {
    error = "the executable's segment is not in the file";
    return 2;
  }
  std::memcpy(ram.data() + kExecutableStart, executable.data(), executable.size());
  if (!applyDump(dir, ram, plan, error)) return 2;

  // The race the dump's hub describes, and that it is the one the oracle was told to make.
  const load::RaceSelection selection = kamata::v1::selectionOf(machine.ram());
  d.word("plan: mode", 0, 0, static_cast<std::uint32_t>(selection.mode), 0);
  d.word("plan: course group", 0, 0, static_cast<std::uint32_t>(selection.group), static_cast<std::uint32_t>(std::stoi(plan["plan_f8"])));
  d.word("plan: direction", 0, 0, selection.reverse ? 1u : 0u, static_cast<std::uint32_t>(std::stoi(plan["plan_f0"])));

  d.saw("course group x direction (group * 2 + direction)", selection.group * 2 + (selection.reverse ? 1 : 0));
  if (const auto number = load::classTableEntry(*context.image, {selection.mode, selection.difficulty, selection.classWord, selection.group}); number.ok() && number.value)
    d.saw("class table entry", *number.value);
  for (std::int32_t p = 0; p < selection.playerCount && p < static_cast<std::int32_t>(sim::kPlayerSpecCount); ++p)
    if (const auto number = load::playerSpecEntry(*context.image, {selection.players[static_cast<std::size_t>(p)].carClass, selection.players[static_cast<std::size_t>(p)].variant}); number.ok())
      d.saw("player specification entry", number.value);

  // The dump's `SimData`, as the snapshot readers make it.
  std::vector<std::string> readerErrors;
  const auto specs = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, readerErrors);
  if (!readerErrors.empty()) {
    error = "the dump's specifications: " + readerErrors.front();
    return 2;
  }
  auto dump = std::make_unique<sim::SimData>();
  machine.withCall([&](kamata::v1::Call& call) {
    kamata::v1::loadTables(call, *dump);
    kamata::v1::loadSetupData(call, *dump);
  });
  dump->specs = specs->specs;
  dump->handlings = specs->handlings;
  dump->engines = specs->engines;

  // The loader's, from the disc.
  const load::EntryReader readEntry = load::archiveEntryReader(*context.game);
  const auto race = load::loadRaceData(context.game->release(), *context.image, selection, readEntry);
  if (!race.ok()) {
    error = "loadRaceData: " + race.error;
    return 2;
  }
  const sim::SimData& ours = *race.value.data;

  compareRecord(d, "constants", 0, ours.constants, dump->constants);
  compareVector(d, "arctangent table", ours.atanTable, dump->atanTable);
  compareRecord(d, "pan weights", 0, ours.sound.pan, dump->sound.pan);
  const std::uint32_t players = static_cast<std::uint32_t>(selection.playerCount);
  for (std::size_t i = 0; i < sim::kSpecCount; ++i) {
    if (i >= sim::kClassSpecCount && i - sim::kClassSpecCount >= players) continue;  // a player that is not in the race has no specification
    compareRecord(d, "specifications", i, ours.specs[i], dump->specs[i]);
    compareRecord(d, "handlings", i, ours.handlings[i], dump->handlings[i]);
    compareRecord(d, "engine data", i, ours.engines[i], dump->engines[i]);
  }
  d.word("class count", 0, 0, static_cast<std::uint32_t>(ours.classCount), static_cast<std::uint32_t>(dump->classCount));
  compareVector(d, "course nodes", ours.course.nodes, dump->course.nodes);
  compareVector(d, "course segments", ours.course.segments, dump->course.segments);
  compareVector(d, "course lanes", ours.course.lanes, dump->course.lanes);
  compareVector(d, "course flags", ours.course.flags, dump->course.flags);
  d.word("course ring", 0, 0, static_cast<std::uint32_t>(ours.course.ring), static_cast<std::uint32_t>(dump->course.ring));
  compareRecord(d, "start grid", 0, ours.startGrid, dump->startGrid);

  // The cars' models, from the car entries the oracle forced: the body file of the model each entry names.
  for (std::uint32_t n = 0; n < static_cast<std::uint32_t>(selection.carCount) && n < sim::kMaxRaceCars; ++n) {
    const std::int32_t model = static_cast<std::int32_t>(kamata::v1::snapshotWord(machine.ram(), kamata::v1::setup_layout::kEntries + kamata::v1::setup_layout::kEntryStride * n));
    if (model < 0 || model >= context.cars->carModels) {
      error = "car " + std::to_string(n) + " has the model " + std::to_string(model) + " in the dump";
      return 2;
    }
    const auto body = readEntry(context.cars->firstCarEntry + static_cast<std::uint32_t>(context.cars->entriesPerCar) * static_cast<std::uint32_t>(model));
    if (!body.ok()) {
      error = "the body of model " + std::to_string(model) + ": " + body.error;
      return 2;
    }
    const auto made = load::loadCarModel(body.value);
    if (!made.ok()) {
      error = "model " + std::to_string(model) + ": " + made.error;
      return 2;
    }
    compareRecord(d, "car models", n, made.value, dump->carModels[n]);
    d.saw("car model", model);
    // The oracle forces the first three words of an entry at state 0x13, after the game's grid order (state 0x11) made the entry: the number and the colour word
    // are the game's own for the grid's model, and `gridEntries` makes them for the same selection.
    const load::CarEntry& entry = race.value.entries[n];
    const std::uint32_t at = kamata::v1::setup_layout::kEntries + kamata::v1::setup_layout::kEntryStride * n;
    d.word("car entries (number, colour)", n, 0xC, static_cast<std::uint32_t>(entry.number), kamata::v1::snapshotWord(machine.ram(), at + 0xC));
    d.word("car entries (number, colour)", n, 0x10, static_cast<std::uint32_t>(entry.colour), kamata::v1::snapshotWord(machine.ram(), at + 0x10));
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_load_dump_check <tree.kotr> [--only TAG...] [--ticks N]\n");
    return 2;
  }
  std::vector<std::string> only;
  for (int i = 2; i < argc; ++i) {
    if (std::string(argv[i]) == "--ticks") {
      ++i;
    } else if (std::string(argv[i]) == "--only") {
      for (++i; i < argc && std::string(argv[i]).rfind("--", 0) != 0; ++i) only.emplace_back(argv[i]);
      --i;
    }
  }
  const std::string disc = kamata::v1::discFromEnvironment();
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  const char* loadsEnvironment = std::getenv("KAMATA_ORACLE_LOADS");
  if (loadsEnvironment == nullptr || *loadsEnvironment == '\0') {
    std::printf("SKIP: set KAMATA_ORACLE_LOADS to the oracle's dump folder\n");
    return kExitSkip;
  }
  const fs::path loads = loadsEnvironment;
  if (!fs::is_directory(loads)) {
    std::printf("SKIP: no dumps at %s (KAMATA_ORACLE_LOADS)\n", loads.string().c_str());
    return kExitSkip;
  }
  std::unique_ptr<Base> base;
  std::string why;
  if (!openBase(argv[1], base, why)) {
    std::printf("SKIP: %s (%s)\n", why.c_str(), argv[1]);
    return kExitSkip;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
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
  const Context context{game.value.get(), &image.value, &game.value->release().geometry};

  std::vector<fs::path> dumps;
  for (const auto& entry : fs::directory_iterator(loads))
    if (entry.is_directory() && fs::exists(entry.path() / "load.txt") &&
        (only.empty() || std::find(only.begin(), only.end(), entry.path().filename().string()) != only.end()))
      dumps.push_back(entry.path());
  std::sort(dumps.begin(), dumps.end());
  if (dumps.empty()) {
    std::printf("SKIP: no dump folder under %s\n", loads.string().c_str());
    return kExitSkip;
  }

  int worst = 0;
  std::map<std::string, std::pair<std::uint64_t, std::uint64_t>> total;  // by table: words compared and differing, over all dumps
  std::map<std::string, int> dumpsOk, dumpsCompared;
  std::map<std::string, std::set<std::int64_t>> seen;
  for (const fs::path& dir : dumps) {
    DumpTally d;
    std::string error;
    const int rc = checkDump(dir, *base, context, d, error);
    const std::string tag = dir.filename().string();
    if (rc == 2) {
      std::printf("%s: ERROR %s\n", tag.c_str(), error.c_str());
      worst = 2;
      continue;
    }
    for (const auto& [kind, values] : d.seen) seen[kind].insert(values.begin(), values.end());
    std::uint64_t compared = 0, differing = 0;
    for (const auto& [table, t] : d.tables) {
      compared += t.compared;
      differing += t.differing;
      total[table].first += t.compared;
      total[table].second += t.differing;
      ++dumpsCompared[table];
      if (t.differing == 0) ++dumpsOk[table];
      if (t.differing != 0) std::printf("  %s / %s: %llu of %llu words differ; first: %s\n", tag.c_str(), table.c_str(), static_cast<unsigned long long>(t.differing),
                                        static_cast<unsigned long long>(t.compared), t.first.c_str());
    }
    std::printf("%s: %llu words compared, %llu differ\n", tag.c_str(), static_cast<unsigned long long>(compared), static_cast<unsigned long long>(differing));
    if (differing != 0 && worst == 0) worst = 1;
  }
  std::printf("\n%-24s %8s %14s %10s\n", "table", "dumps ok", "words", "differ");
  for (const auto& [table, t] : total)
    std::printf("%-24s %3d of %-3d %14llu %10llu\n", table.c_str(), dumpsOk[table], dumpsCompared[table], static_cast<unsigned long long>(t.first), static_cast<unsigned long long>(t.second));
  std::printf("\ncoverage (distinct values the dumps exercised):\n");
  for (const auto& [kind, values] : seen) {
    std::printf("  %s: %zu:", kind.c_str(), values.size());
    for (const std::int64_t v : values) std::printf(" %lld", static_cast<long long>(v));
    std::printf("\n");
  }
  return worst;
}
