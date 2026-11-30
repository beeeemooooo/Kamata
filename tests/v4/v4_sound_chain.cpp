// V4 for the chain from the cars' sound to the driver's batch on the oracle's trace of r4 (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.7): for every tick with the update tree and an
// entry of 0x29F990, the port's cars' sound is run from that entry, the port's flush from the memory the flush entry holds with the port's own output put over it, and the events
// that result are compared with the batch the game sends at the next flush entry. Built in the V0 presets only. Needs the trace and the disc; skipped (77) without them.
//
//   v4_sound_chain <sound.kosn> [--mode N]    every batch must equal; then two negative controls (one bit of the first car's position; the lowest bit of the voice-block bytes the port's
//                                             cars' sound gave in the first tick it wrote them), the second of which must differ. Exit 0 equal, 1 different or the control not seen, 2 on an error, 77 with no
//                                             trace, no disc or a trace with no entry state.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "v4/sound_chain_replay.h"
#include "v4/sound_tables_for_trace.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;

void print(const v4::ChainReplayResult& r) {
  const v4::FlushReplayResult& f = r.flush;
  std::printf("chain: %u flush entries, %u of them over the port's own cars' sound output (%u plain: the game's loading and waits), %u cars' windows refused by the port, %u with a loader note\n",
              f.entries, r.chainedEntries, r.plainEntries, r.refusedCars, r.carsLoaderNotes);
  std::printf("  bytes of the flush entries' records from the port: %llu (%llu differ from the game's); in the voice block %llu, of which %llu changed by the cars' sound\n",
              static_cast<unsigned long long>(r.bytesFromPort), static_cast<unsigned long long>(r.bytesFromPortDiffering), static_cast<unsigned long long>(r.voiceBlockBytesFromPort),
              static_cast<unsigned long long>(r.voiceBlockBytesChanged));
  std::printf("  batches compared %u (%u with events), %u differ; %u flush refusals, %u flush loader notes; %u stop-alls, %u batches after them\n  events compared, equal:", f.batches, f.batchesWithEvents,
              f.differingBatches, f.refusedByPort, f.loaderNotes, f.stopAlls, f.batchesAfterStopAll);
  for (const auto& [name, n] : f.events) std::printf(" %s %u,", name.c_str(), n);
  std::printf("\n");
  for (const std::string& line : f.differences) std::printf("  DIFFERENCE %s\n", line.c_str());
  for (const std::string& line : f.notes) std::printf("  note %s\n", line.c_str());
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
  const v4::ChainReplayResult result = v4::replayChainOnTrace(trace.value, *tables.data, v4::ChainMutation::None);
  if (!result.error.empty()) {
    std::printf("ERROR: %s\n", result.error.c_str());
    return 2;
  }
  if (result.chainedEntries == 0) {
    std::printf("SKIP: the trace holds no tick with the tree's call, an entry of 0x29F990 and the flush's entry (a version 2 trace)\n");
    return kExitSkip;
  }
  print(result);
  const v4::ChainReplayResult carControl = v4::replayChainOnTrace(trace.value, *tables.data, v4::ChainMutation::CarPosition);
  std::printf("control 1 (one bit of the first car's position, the cars' sound's input): %u batches differ%s\n", carControl.flush.differingBatches,
              carControl.flush.differingBatches == 0 ? " (the bit does not reach a batch; the cars' own test sees it in the records)" : "");
  const v4::ChainReplayResult voiceControl = v4::replayChainOnTrace(trace.value, *tables.data, v4::ChainMutation::VoiceBlockBytes);
  const bool seen = voiceControl.mutationApplied && voiceControl.flush.differingBatches > 0;
  std::printf("negative control (the port's voice-block bytes of the first tick the cars' sound wrote them, lowest bit flipped): %u batches differ: %s\n", voiceControl.flush.differingBatches,
              seen ? "differs, as it must" : "NOT SEEN");
  if (!seen) return 1;
  const v4::FlushReplayResult& f = result.flush;
  const bool failed = f.differingBatches != 0 || f.refusedByPort != 0 || f.loaderNotes != 0 || f.batchesWithEvents == 0 || f.mapConflicts != 0 || result.refusedCars != 0 ||
                      result.carsLoaderNotes != 0 || result.bytesFromPortDiffering != 0 || result.voiceBlockBytesChanged == 0;
  std::printf("%s\n", failed ? "FAIL: the chain from the port's cars' sound through its flush does not give the batches of the oracle"
                             : "PASS: every batch of the oracle equals the events of the port's flush over the port's own cars' sound output");
  return failed ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v4_sound_chain <sound.kosn> [--mode N]\n");
    return 2;
  }
  std::int32_t mode = 0;
  if (argc >= 4 && std::string(argv[2]) == "--mode") mode = std::atoi(argv[3]);
  return run(argv[1], mode);
}
