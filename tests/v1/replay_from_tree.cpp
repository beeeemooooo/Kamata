// A replay file (docs/formats/REPLAY.md) from a recording of the update tree: what the host gave the race, read back from the oracle's states of every call (K3 S2,
// docs/behaviour/pads.md 8). Record 0 is the tick before the recording's first call (the first call is the second tick of the race: setup-and-seed.md 12.6) with the
// first call's sample; record t is the sample of call t - 1. The header holds how the race started (`race_start.h`) and the two players' setup records.
//
//   v1_replay_from_tree <out.krpl> <tree.kotr>...
//   exit 0 written, 1 the recording is not one a run can start from (the frame word does not count one a call), 2 an error, 77 no snapshot
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/maths_fingerprint.h"
#include "core/replay.h"
#include "disc_race_data.h"
#include "oracle_import/oracle_tree.h"
#include "pad_samples.h"
#include "replay_start.h"
#include "host/race_start.h"
#include "host/replay_input.h"
#include "load/sound_load.h"
#include "read_file.h"
#include "setup_data_load.h"
#include "sim/pad_sample.h"
#include "sim_image.h"
#include "sound_load_frame.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

void appendSamples(std::vector<std::uint8_t>& inputs, const kamata::sim::PadSamples& samples) {
  for (const kamata::sim::PadSample& sample : samples) {
    std::array<std::uint8_t, kamata::sim::kPadSampleBytes> bytes{};
    kamata::sim::encodePadSample(sample, bytes);
    inputs.insert(inputs.end(), bytes.begin(), bytes.end());
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: v1_replay_from_tree <out.krpl> <tree.kotr>...\n");
    return 2;
  }
  kamata::core::Replay replay;
  kamata::host::RaceStart start;
  std::vector<std::uint8_t> setupRecords;
  std::uint32_t calls = 0, firstFrameWord = 0;
  bool introSeen = false;
  for (int f = 2; f < argc; ++f) {
    std::vector<std::uint8_t> file;
    if (!kamata::v1::readFileBytes(argv[f], file)) {
      std::printf("SKIP: no snapshot file at %s\n", argv[f]);
      return 77;
    }
    auto opened = TreeReader::open(file);
    if (!opened.ok()) {
      std::printf("ERROR: %s: %s\n", argv[f], opened.error.c_str());
      return 2;
    }
    TreeReader reader = std::move(opened.value);
    kamata::v1::TreeMachine machine;
    std::vector<std::string> errors;
    TreeRecord record;
    while (reader.next(record)) {
      if (record.kind != TreeRecordKind::Entry) continue;
      const char* why = nullptr;
      if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      const auto state = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, errors);
      if (!state || !errors.empty()) {
        std::printf("ERROR: the snapshot does not load: %s\n", errors.empty() ? "no state" : errors.front().c_str());
        return 2;
      }
      const kamata::sim::PadSamples samples = kamata::v1::samplesOf(*state);
      if (calls == 0) {
        firstFrameWord = state->words.frameWord;
        if (const std::string why = kamata::v1::startBlockFromFirstCall(machine, *state, start, setupRecords); !why.empty()) {
          std::printf("ERROR: %s\n", why.c_str());
          return 2;
        }
        appendSamples(replay.inputs, samples);  // record 0: the tick before the first call
      } else if (state->words.frameWord != firstFrameWord + calls) {
        std::printf("the frame word is %u at call %u, expected %u: not one a call\n", state->words.frameWord, calls, firstFrameWord + calls);
        return 1;
      }
      // The intro's end, as the free run finds it (`v1_free_run`: the intro camera's request shows in the call, and it is not the first call, which has no state of its own
      // before it): the replay's record t = call + 1.
      if (!introSeen && calls != 0 && state->race.modeSeen == 1 && state->race.gameMode == 0) {
        introSeen = true;
        start.introTicks = calls + 1;
      }
      appendSamples(replay.inputs, samples);
      ++calls;
    }
    if (!reader.ok()) {
      std::printf("ERROR: %s: %s\n", argv[f], reader.error().c_str());
      return 2;
    }
  }
  replay.header.seed = start.seed;
  replay.header.maths_hash = kamata::core::mathsFingerprint();
  replay.header.port_count = kamata::sim::kPadCount;
  replay.header.record_size = kamata::sim::kPadSampleBytes;
  replay.header.build_id = "k3-s2 tree-import";
  replay.header.race_start = kamata::host::encodeRaceStart(start);
  replay.header.controls = setupRecords;
  const auto bytes = kamata::core::encodeReplay(replay);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  std::ofstream out(argv[1], std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.value.data()), static_cast<std::streamsize>(bytes.value.size()));
  if (!out) {
    std::printf("ERROR: cannot write %s\n", argv[1]);
    return 2;
  }
  std::printf("%s: %zu records (%u calls), intro ends at record %u, frame word starts at %u, seed %u\n", argv[1], replay.tickCount(), calls, start.introTicks, start.frameWordStart, start.seed);
  return 0;
}
