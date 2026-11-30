// V4 for the cars' sound on the oracle's trace of r4 (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.6): the port's `stepCarSoundTick` run from the memory the oracle captured at each
// entry of 0x29F990, against what the game wrote before its call of the flush and the voice block the flush found. Built in the V0 presets only (the state loader needs the execution
// layer's headers). Needs the trace and the user's disc (the sound loader's tables: the cars' engines, the constants); skipped (77) without them.
//
//   v4_sound_cars <sound.kosn> [--mode N]     every window must equal; then a negative control (one bit of the first car's position changed), which must differ. Exit 0 equal,
//                                             1 different or the control not seen, 2 on an error, 77 with no trace, no disc or a trace with no entry state of 0x29F990.
//                                             The disc is named by KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; the race's cars are the ones the trace's first entry holds.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "v4/captured_image.h"
#include "v4/sound_cars_replay.h"
#include "v4/sound_tables_for_trace.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;

void print(const v4::CarsReplayResult& r) {
  std::printf("cars' sound replay: %u windows (%u with a car that sounds), %u differ, %u refused by the port, %u with a loader note\n", r.windows, r.windowsWithCars, r.differingWindows, r.refusedByPort,
              r.loaderNotes);
  std::printf("  bytes of the exit and flush records compared: %llu (%llu of them changed by the game), not compared (not captured at the entry and not modelled): %llu\n",
              static_cast<unsigned long long>(r.bytesCompared), static_cast<unsigned long long>(r.bytesChangedByGame), static_cast<unsigned long long>(r.bytesNotCompared));
  std::printf("  constants: %u words captured by the trace, %u differ from the loader's\n", r.constantsCaptured, r.constantsDiffering);
  for (const auto& [place, count] : r.differencesByPlace) std::printf("  DIFFERS %s: %llu bytes, first at tick %u\n", place.c_str(), static_cast<unsigned long long>(count), r.firstTickByPlace.at(place));
  for (const std::string& line : r.differences) std::printf("  DIFFERENCE %s\n", line.c_str());
  for (const std::string& line : r.constantDifferences) std::printf("  CONSTANT %s\n", line.c_str());
  for (const std::string& line : r.notes) std::printf("  note %s\n", line.c_str());
}

int run(const char* path, std::int32_t mode) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::printf("SKIP: no trace at %s\n", path);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto trace = oracle_import::parseOracleSoundTrace(file);
  if (!trace.ok()) {
    std::printf("ERROR: %s\n", trace.error.c_str());
    return 2;
  }
  const v4::TraceSoundTables tables = v4::soundTablesForTrace(trace.value, mode);
  if (!tables.skip.empty()) {
    std::printf("SKIP: %s\n", tables.skip.c_str());
    return kExitSkip;
  }
  if (!tables.data) {
    std::printf("ERROR: %s\n", tables.error.c_str());
    return 2;
  }
  const sim::SoundData& tablesData = *tables.data;
  std::size_t percents = 0;
  for (const std::int32_t percent : tablesData.cars.enginePercents) percents += percent != 0;
  std::printf("engine percents the loader read from the executable's function 0x29BDB8: %zu non-zero of %zu (the race does not read them: not compared)\n", percents, tablesData.cars.enginePercents.size());
  // The five ceilings of the engines' layers, read from 0x29BDB8's stores. r4 (one screen) reads [0], [1] and [3] from the oracle's memory, where they equal these; [2] and [4] are what
  // the replay and the split read (the oracle's r4 memory never held [4]: it was taken as 0 before, which silenced the other cars' engines in a replay).
  constexpr std::array<std::int32_t, 5> kCeilings = {32000, 30000, 28000, 32976, 0x538E};
  std::printf("engine ceilings the loader read from 0x29BDB8: %d %d %d %d %d\n", tablesData.cars.engineCeilings[0], tablesData.cars.engineCeilings[1], tablesData.cars.engineCeilings[2],
              tablesData.cars.engineCeilings[3], tablesData.cars.engineCeilings[4]);
  if (tablesData.cars.engineCeilings != kCeilings) {
    std::printf("FAIL: the engine ceilings are not the US release's\n");
    return 1;
  }
  const v4::CarsReplayResult result = v4::replayCarsOnTrace(trace.value, tablesData, false);
  if (!result.error.empty()) {
    std::printf("ERROR: %s\n", result.error.c_str());
    return 2;
  }
  if (result.windows == 0) {
    std::printf("SKIP: the trace holds no entry state of 0x29F990 with its exit (a version 2 trace)\n");
    return kExitSkip;
  }
  print(result);
  std::printf("  addresses no window compared: %zu of the exit records (what the closure wrote), %zu of the flush entries\n", result.uncomparedExit.size(), result.uncomparedFlush.size());
  std::size_t varyingExit = 0, varyingFlush = 0;
  for (const auto& [address, values] : result.valuesExit) varyingExit += values.size() > 1;
  for (const auto& [address, values] : result.valuesFlush) varyingFlush += values.size() > 1;
  std::printf("  of them the oracle's value is not one value in every window (a write the port's state could miss): %zu of the exit records, %zu of the flush entries\n", varyingExit, varyingFlush);
  if (const char* dump = std::getenv("KAMATA_V4_UNCOMPARED")) {  // the addresses, for the intersection with the oracle's census of the bytes the closure wrote (o3-reads-r4.tsv)
    std::ofstream out(dump);
    for (const std::uint32_t a : result.uncomparedExit) out << "exit " << a << ' ' << result.valuesExit.at(a).size() << '\n';
    for (const std::uint32_t a : result.uncomparedFlush) out << "flush " << a << ' ' << result.valuesFlush.at(a).size() << '\n';
  }
  const v4::CarsReplayResult control = v4::replayCarsOnTrace(trace.value, tablesData, true);
  const bool seen = control.differingWindows > 0;
  std::printf("negative control (one bit of the first car's position changed in the first window with a car): %u windows differ: %s\n", control.differingWindows, seen ? "differs, as it must" : "NOT SEEN");
  if (!seen) return 1;
  const bool failed = result.differingWindows != 0 || result.refusedByPort != 0 || result.loaderNotes != 0 || result.windowsWithCars == 0 || result.constantsDiffering != 0;
  std::printf("%s\n", failed ? "FAIL: the port's cars' sound does not give what the oracle's did" : "PASS: every window of the oracle equals the port's cars' sound from the state at its entry");
  return failed ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v4_sound_cars <sound.kosn> [--mode N]\n");
    return 2;
  }
  std::int32_t mode = 0;
  if (argc >= 4 && std::string(argv[2]) == "--mode") mode = std::atoi(argv[3]);
  return run(argv[1], mode);
}
