// `sim::setup` against the game's own result (docs/behaviour/setup-and-seed.md 9.5 and 12.6): from a zero state, the race configuration, the seed and the data of
// a recording's first call of the update tree, the set-up and one tick of the tree must give the state the recording's first call holds, field for field, but
// for the fields of the exclusion list (setup_whole_check.h). The owner's race (mode 0, a player, 13 computer-driven cars) and a demo race (mode 8, ten cars,
// no player) are the recordings of the K1 gate.
//
//   v1_setup_first_tick <tree.kotr>
//   exit 0 when the state is exact, 1 when it differs, 2 an error, 77 no snapshot
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "setup_whole_check.h"
#include "tree_machine.h"

namespace {

using namespace kamata::v1;
using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

constexpr int kExitSkip = 77;

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_setup_first_tick <tree.kotr>\n");
    return 2;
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
  TreeMachine machine;
  TreeRecord record;
  while (reader.next(record)) {
    if (record.kind != TreeRecordKind::Entry) continue;
    const char* why = nullptr;
    if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
      std::printf("ERROR: %s\n", why);
      return 2;
    }
    std::vector<std::string> errors;
    const auto expected = loadState({machine.mutableRam(), machine.mutableScratchpad()}, errors);
    if (!expected || !errors.empty()) {
      std::printf("%s: the snapshot does not load: %s\n", argv[1], errors.empty() ? "no state" : errors.front().c_str());
      return 1;
    }
    std::printf("%s: mode %d, %d cars (%d players, %d computer-driven)\n", argv[1], expected->race.raceMode, expected->race.carCount, expected->race.playerCount,
                expected->race.computerCount);
    const int failures = checkWholeSetup(machine, *expected);
    std::printf(failures == 0 ? "OK\n" : "FAILED: %d part(s) differ\n", failures);
    return failures == 0 ? 0 : 1;
  }
  std::printf("ERROR: no entry record in %s\n", argv[1]);
  return 2;
}
