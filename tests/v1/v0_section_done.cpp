// V0 for a section done (src/sim/lap_times_stage.h `stepSectionDone`, docs/behaviour/rules.md 3, K6 M1b D1080): the generated `0x2149E0` against the port over a real image whose
// inputs are fuzzed, the checkpoint race's time extension included. The generated function runs on the machine of the oracle's entry snapshot with the voice start `0x2963F0` a
// recorder of the test (its arguments are checked, and the port's callee counts the same starts); its callee `0x2146B0` (frames to shown milliseconds, which draws from the first
// random stream) is the generated one. The port runs over the state the loader reads from the same memory. Compared: the race record after, the first random stream, and the voice starts.
//
//   v0_section_done <tree.kotr> [--iterations N] [--seed S]
//
// Skipped (77) without the snapshot. Fuzzed: the car's laps and section, the race mode (not 6: the second player's tables are not in the image), the game mode and the mode the machine
// saw, the checkpoint flag, the clock, the lap times and stamps, the limit, the extension index and the table (a block of the image's free memory, its pointer and count in the hub).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/bound_support.h"
#include "sim/lap_times_stage.h"
#include "sim/random.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_002149E0_0x2149e0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
// The function names its callees in a branch it takes only when the registry lacks one; every one is registered below, so these only satisfy the linker.
void sub_002963F0_0x2963f0(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;

constexpr std::uint32_t kHub = 0x1DBFCE0u;
constexpr std::uint32_t kRaceMode = kHub + 0x0, kCheckpointRace = kHub + 0x14, kLapThreshold = kHub + 0x2C, kPlayerList = kHub + 0x38;
constexpr std::uint32_t kTablePointer = kHub + 0x384, kTableCount = kHub + 0x388;
constexpr std::uint32_t kGameMode = kHub + 0x460, kModeSeen = kHub + 0x464, kLapMilliseconds = kHub + 0x614, kSectionStamps = kHub + 0x7F8, kRaceClock = kHub + 0xCA8;
constexpr std::uint32_t kBestChanged = kHub + 0xCD0, kSignTimers = kHub + 0xCD4, kTimeLimit = kHub + 0xD34, kBonusIndex = kHub + 0xD3C;
constexpr std::uint32_t kCarLap = 0x204, kCarPreviousLap = 0x20C, kCarSection = 0x210;
constexpr std::uint32_t kTableBytes = 0x400;

struct Voice {
  std::int32_t group, pitch, volume, pan, flag, handle, ramp;
};
std::vector<Voice> g_voices;

std::int32_t argument(R5900Context* ctx, unsigned n) { return static_cast<std::int32_t>(GPR_U32(ctx, 4 + n)); }
// 0x2963F0(group, pitch, volume, pan, flag, handle, ramp): the extension's voice is (7, -1, 48000, 0x20, 1, 0, 0).
void recordVoice(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_voices.push_back({argument(ctx, 0), argument(ctx, 1), argument(ctx, 2), argument(ctx, 3), argument(ctx, 4), argument(ctx, 5), argument(ctx, 6)});
  ctx->pc = GPR_U32(ctx, 31);
}

struct PortCallees {
  kamata::sim::SimState& state;
  kamata::sim::Car& car;
  unsigned voices = 0;
  std::uint32_t draw() {
    const kamata::sim::RandomStep step = kamata::sim::nextRandom(state.words.randomFirst);
    state.words.randomFirst = step.state;
    return step.value;
  }
  void requestSound(std::int32_t) {}
  void startExtensionVoice() { ++voices; }
  void carsSoundTheirMarks() {}
  void engageClutches() {}
  std::uint16_t padWordOf(std::int32_t) { return 0; }
  void setExitCode(std::int32_t) {}
  kamata::sim::Car& playerCar(std::int32_t) { return car; }
};

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }
std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}

template <std::size_t N>
std::uint32_t pick(Rng& rng, const std::uint32_t (&values)[N]) { return values[rng.below(N)]; }

// A block of the image that nothing has written (zero in the base image's RAM), for the extensions' table: found from the top of the heap's region down.
std::uint32_t freeBlock(std::span<const std::uint8_t> ram) {
  for (std::uint32_t at = 0x1D00000u; at > 0x1000000u; at -= kTableBytes) {
    bool zero = true;
    for (std::uint32_t i = 0; i < kTableBytes && zero; ++i) zero = ram[at + i] == 0;
    if (zero) return at;
  }
  return 0;
}

struct Inputs {
  std::vector<std::uint8_t> table;
};

Inputs fuzzWords(std::span<std::uint8_t> ram, Rng& rng, std::uint32_t tableAt) {
  static const std::uint32_t modes[] = {0, 0, 0, 1, 2, 3, 4, 5};   // race mode 6 needs the second player's tables
  static const std::uint32_t gameModes[] = {0xFFFFFFFFu, 0, 1, 2, 3, 3, 3, 3, 4, 5, 6};
  static const std::uint32_t seen[] = {0, 1, 2, 3, 3, 3, 4, 5, 6};
  static const std::uint32_t limits[] = {0, 1, 0x100, 0xCA8, 0x1700, 0x1732, 0x1733, 0x1734, 0x2000, 0xFFFFFFFFu};
  static const std::uint32_t clocks[] = {0, 1, 100, 5000, 0x34BBF, 0x7FFFFFFFu};
  static const std::uint32_t stamps[] = {0, 0, 0xFFFFFFFFu, 1, 99, 4000, 0xFFFFF000u};
  put32(ram, kRaceMode, modes[rng.below(8)]);
  put32(ram, kCheckpointRace, rng.below(4) == 0 ? 0u : 1u);
  put32(ram, kLapThreshold, rng.below(6));
  put32(ram, kGameMode, pick(rng, gameModes));
  put32(ram, kModeSeen, pick(rng, seen));
  put32(ram, kRaceClock, pick(rng, clocks));
  put32(ram, kBestChanged, rng.below(3) == 0 ? 1u : 0u);
  for (std::uint32_t n : {0u, 1u, 4u, 5u}) put32(ram, kSignTimers + 4 * n, rng.below(3) == 0 ? 0u : rng.below(0x200));
  put32(ram, kTimeLimit, pick(rng, limits));
  for (std::uint32_t n = 0; n < 100; ++n) put32(ram, kLapMilliseconds + 4 * n, rng.below(5) == 0 ? 0u : rng.below(150000));
  for (std::uint32_t n = 0; n < 300; ++n) put32(ram, kSectionStamps + 4 * n, pick(rng, stamps));
  const std::uint32_t car = get32(ram, kPlayerList);
  put32(ram, car + kCarLap, rng.below(5));
  put32(ram, car + kCarPreviousLap, 1 + rng.below(rng.below(8) == 0 ? 120u : 4u));
  put32(ram, car + kCarSection, rng.below(3));
  Inputs in;
  const std::uint32_t count = rng.below(6) == 0 ? 0u : 1 + rng.below(12);
  for (std::uint32_t i = 0; i < count; ++i) in.table.push_back(static_cast<std::uint8_t>(rng.below(4) == 0 ? 0xFFu : rng.below(12)));
  std::memcpy(ram.data() + tableAt, in.table.data(), in.table.size());
  put32(ram, kTablePointer, tableAt);
  put32(ram, kTableCount, count);
  put32(ram, kBonusIndex, rng.below(7) == 0 ? rng.below(40) : rng.below(count + 2));
  return in;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x53454354ull;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else path = argv[i];
  }
  std::vector<std::uint8_t> file;
  if (path == nullptr || !readFile(path, file)) {
    std::printf("SKIP: no snapshot file%s%s\n", path ? " at " : "", path ? path : "");
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  TreeRecord record;
  bool loaded = false;
  while (reader.next(record)) {
    if (record.kind != TreeRecordKind::Entry) continue;
    const char* why = nullptr;
    if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
      std::printf("ERROR: %s\n", why);
      return 2;
    }
    loaded = true;
    break;
  }
  if (!loaded) {
    std::printf("ERROR: no entry record in %s\n", path);
    return 2;
  }
  const std::vector<std::uint8_t> baseRam(machine.ram().begin(), machine.ram().end());
  const std::vector<std::uint8_t> baseScratch(machine.scratchpad().begin(), machine.scratchpad().end());
  const std::uint32_t tableAt = freeBlock(machine.ram());
  if (tableAt == 0) {
    std::printf("ERROR: no free block in the image for the table\n");
    return 2;
  }
  std::vector<std::string> loaderErrors;
  const auto data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
  machine.withCall([&](kamata::v1::Call& call) { if (data) kamata::v1::loadTables(call, *data); });   // the constants the rules read (the clock's step) come from the data section

  machine.registerFunction(0x2149E0u, &sub_002149E0_0x2149e0);
  machine.registerFunction(0x2963F0u, &recordVoice);

  Rng rng(seed);
  unsigned compared = 0, refused = 0, raceDiffs = 0, wordDiffs = 0, voiceDiffs = 0, extended = 0, printed = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    const Inputs in = fuzzWords(machine.mutableRam(), rng, tableAt);
    const std::uint32_t car = get32(machine.ram(), kPlayerList);
    auto ours = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    auto ourData = std::make_unique<kamata::sim::SimData>(*data);
    ourData->rules.timeExtensions = in.table;
    kamata::sim::Car& portCar = kamata::sim::bound::poolCar(*ours, ours->race.playerList[0]);
    const std::int32_t limitBefore = ours->race.timeLimit;

    PortCallees callees{*ours, portCar};
    kamata::sim::RulesView view{ourData->rules, {}, ourData->constants.rules.lapClockStep, ourData->constants.timeStep};
    if (kamata::sim::stepSectionDone(ours->race, portCar, view, callees) != kamata::sim::RulesOutcome::Done) {
      ++refused;   // a lap or a section beyond the tables
      continue;
    }

    g_voices.clear();
    machine.callFunction(0x2149E0u, {car, 0});
    const auto reference = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    ++compared;
    const bool sameRace = std::memcmp(&reference->race, &ours->race, sizeof reference->race) == 0;
    const bool sameWords = reference->words.randomFirst == ours->words.randomFirst;
    bool sameVoices = g_voices.size() == callees.voices;
    for (const Voice& v : g_voices) sameVoices = sameVoices && v.group == 7 && v.pitch == -1 && v.volume == 48000 && v.pan == 0x20 && v.flag == 1 && v.handle == 0 && v.ramp == 0;
    if (ours->race.timeLimit != limitBefore || callees.voices != 0) ++extended;
    if (!sameRace) ++raceDiffs;
    if (!sameWords) ++wordDiffs;
    if (!sameVoices) ++voiceDiffs;
    if ((!sameRace || !sameWords || !sameVoices) && printed++ < 3) {
      std::printf("iteration %u (seed %llu): %s%s%s\n", n, static_cast<unsigned long long>(seed), sameRace ? "" : "the race record differs ", sameWords ? "" : "the random stream differs ",
                  sameVoices ? "" : "the voice starts differ");
      std::printf("  limit before %d, generated %d, port %d; index generated %d, port %d; voices generated %zu, port %u\n", limitBefore, reference->race.timeLimit, ours->race.timeLimit,
                  reference->race.bonusIndex, ours->race.bonusIndex, g_voices.size(), callees.voices);
      // The words of the hub where the two records differ: the port's record stored over a copy of the generated side's memory, compared with it.
      std::vector<std::uint8_t> ram(machine.ram().begin(), machine.ram().end());
      std::vector<std::uint8_t> scratch(machine.scratchpad().begin(), machine.scratchpad().end());
      kamata::v1::storeState(*ours, {std::span<std::uint8_t>(ram), std::span<std::uint8_t>(scratch)});
      unsigned shown = 0;
      for (std::uint32_t at = kHub; at < kHub + 0x1000 && shown < 8; at += 4)
        if (get32(ram, at) != get32(machine.ram(), at)) {
          std::printf("  hub +0x%X: generated 0x%08X port 0x%08X\n", at - kHub, get32(machine.ram(), at), get32(ram, at));
          ++shown;
        }
    }
  }
  std::printf("%u runs compared (%u refused by the port, %u with the time extended): %u with a different race record, %u with a different random stream, %u with different voice starts, %u violations\n",
              compared, refused, extended, raceDiffs, wordDiffs, voiceDiffs, machine.violations().count);
  return (raceDiffs != 0 || wordDiffs != 0 || voiceDiffs != 0 || machine.violations().count != 0 || compared == 0 || extended == 0) ? 1 : 0;
}
