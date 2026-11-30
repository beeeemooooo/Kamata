// V4 for the sound flush on the oracle's trace of r4 (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.5): the port's flush, run from the memory the oracle captured at each entry of
// `0x294F08`, against the batches the driver was sent. Built in the V0 presets only (the state loader of the V1 tests needs the execution layer's headers).
//
//   v4_sound_flush <sound.kosn> [--mode N]
//                                   the replay of sound_flush_replay.h over the whole trace: every batch must equal the events of the flushes before it, the port must refuse nothing and
//                                   the loader must have nothing to say about the captured records; then a negative control, a copy of the trace up to the first batch with a voice's
//                                   attributes with one level of that batch changed, which must differ. Exit 0 equal, 1 different or the control not seen, 2 on an error, 77 with no
//                                   trace file or a trace with no entry states (a version 1 trace). With the disc named (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD) the samples are compared
//                                   as `SampleRef`s of the sound loader's tables for a race of mode N (default 0, r4's), each address of the game's sound memory learned from the loader's
//                                   groups; without the disc they are compared as the addresses (K4 O2), and the run says which mode it ran. The cars' engine banks are not the loader's (Q3): their addresses stay addresses.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <iterator>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "load/disc_game.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "v4/sound_flush_replay.h"
#include "sim/race_mode_rules.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;
constexpr std::uint32_t kVoiceAttributes = 0x7240;
constexpr std::size_t kLevelsWord = 2;  // after the command's number: the voice's bit, the fields' mask, the levels

// A copy of the trace that ends at the first batch with a voice's attributes, with the first word of that voice's levels changed. `changed` says whether there was one.
oracle_import::OracleSoundTrace traceWithOneLevelChanged(const oracle_import::OracleSoundTrace& trace, bool& changed) {
  oracle_import::OracleSoundTrace copy = trace;
  changed = false;
  for (std::size_t t = 0; t < copy.ticks.size() && !changed; ++t) {
    for (oracle_import::OracleSoundRecord& record : copy.ticks[t].records) {
      auto* call = std::get_if<oracle_import::OracleSoundCall>(&record);
      if (call == nullptr || call->function != oracle_import::kSoundBatchCall) continue;
      const auto commands = oracle_import::splitSoundBatch(call->sent);
      if (!commands.ok()) continue;
      std::size_t at = 0;  // the word the command's number is at
      for (const oracle_import::SoundBatchCommand& command : commands.value) {
        if (command.number == kVoiceAttributes) {
          call->sent[4 * (at + 1 + kLevelsWord)] ^= 1;
          changed = true;
          break;
        }
        at += 1 + command.words.size();
      }
      if (changed) break;
    }
    if (changed) copy.ticks.resize(t + 1);
  }
  return copy;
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
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  std::optional<sim::SoundData> real;
  if (!disc.empty()) {
    auto game = load::DiscGame::open(disc);
    if (!game.ok()) {
      std::printf("ERROR: %s\n", game.error.c_str());
      return 2;
    }
    load::SoundLoadRequest request{.mode = kamata::sim::checkedRaceMode(mode)};
    if (const char* cars = std::getenv("KAMATA_V4_CARS")) {
      std::istringstream list(cars);
      for (std::size_t i = 0; i < request.engineCars.size(); ++i) {
        int a = 0, m = 0, c = 0;
        char sep1 = 0, sep2 = 0;
        if (!(list >> a >> sep1 >> m >> sep2 >> c)) break;
        request.engineCars[i] = {a != 0, static_cast<std::uint8_t>(m), static_cast<std::uint8_t>(c)};
      }
    }
    auto made = game.value->soundData(request);
    if (!made.ok()) {
      std::printf("ERROR: the sound tables: %s\n", made.error.c_str());
      return 2;
    }
    real = std::move(made.value);
  } else {
    std::printf("mode: samples as the game's addresses (no disc named; with KAMATA_DISC_FOLDER or KAMATA_DISC_CHD they are compared as references)\n");
  }
  if (real) std::printf("mode: samples as references of the sound loader's tables (mode %d of the game)\n", static_cast<int>(mode));
  const v4::FlushReplayResult result = v4::replayFlushOnTrace(trace.value, real ? &*real : nullptr);
  if (!result.error.empty()) {
    std::printf("ERROR: %s\n", result.error.c_str());
    return 2;
  }
  if (result.entries == 0) {
    std::printf("SKIP: the trace holds no state at an entry of the flush (a version 1 trace)\n");
    return kExitSkip;
  }
  std::printf("flush replay: %u entries replayed, %u batches compared (%u with events), %u differ; %u entries after the last batch, %u with the driver off (%u events dropped by them), %u refused by the port, %u with a loader note\n",
              result.entries, result.batches, result.batchesWithEvents, result.differingBatches, result.entriesWithoutBatch, result.driverOffEntries, result.eventsDroppedWithDriverOff,
              result.refusedByPort, result.loaderNotes);
  std::printf("  %u stop-alls (0x2965D8: the key-off masks equal the port's), %u batches after them compared with the empty batch the port gives (%u events of the flush before them dropped; streams.md 7, D669, D684)\n"
              "  events compared, equal:",
              result.stopAlls, result.batchesAfterStopAll, result.eventsDroppedByStopAll);
  for (const auto& [name, n] : result.events) std::printf(" %s %u,", name.c_str(), n);
  std::printf("\n");
  for (const std::string& line : result.stopAllBatches) std::printf("  after a stop-all, %s\n", line.c_str());
  if (real) std::printf("  samples as references: %u addresses of the game's sound memory learned from the loader's groups (%u conflicts); equal voice events with a reference %u, with a kept address %u\n",
                        result.addressesMapped, result.mapConflicts, result.sampleEventsReal, result.sampleEventsAddress);
  for (const std::string& line : result.differences) std::printf("  DIFFERENCE %s\n", line.c_str());
  for (const std::string& line : result.notes) std::printf("  note %s\n", line.c_str());

  bool changed = false;
  const auto control = traceWithOneLevelChanged(trace.value, changed);
  const v4::FlushReplayResult controlResult = v4::replayFlushOnTrace(control, real ? &*real : nullptr);
  const bool seen = changed && controlResult.differingBatches > 0;
  std::printf("negative control (one level changed in the first batch with a voice's attributes, %u batches replayed): %s\n", controlResult.batches, seen ? "differs, as it must" : "NOT SEEN");
  if (!seen) return 1;
  const bool failed = result.differingBatches != 0 || result.refusedByPort != 0 || result.loaderNotes != 0 || result.batchesWithEvents == 0 || result.mapConflicts != 0 || (real && result.sampleEventsReal == 0);
  std::printf("%s\n", failed ? "FAIL: the port's flush does not give the batches of the oracle"
                             : "PASS: every batch of the oracle equals the events of the port's flush from the state at the entries before it");
  return failed ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v4_sound_flush <sound.kosn> [--mode N]\n");
    return 2;
  }
  std::int32_t mode = 0;
  if (argc >= 4 && std::string(argv[2]) == "--mode") mode = std::atoi(argv[3]);
  return run(argv[1], mode);
}
