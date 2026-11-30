#pragma once
// How a race started, read from the oracle's memory at the entry of the update tree's first call (the start block of a replay file, docs/formats/REPLAY.md 2.1), shared by
// v1_replay_from_tree and v1_replay_from_trace (K6 M0). Test tool.
#include <cstdint>
#include <string>
#include <vector>

#include "core/maths_fingerprint.h"
#include "disc_race_data.h"
#include "host/race_start.h"
#include "load/sound_load.h"
#include "setup_data_load.h"
#include "sim_image.h"
#include "sound_load_frame.h"
#include "tree_machine.h"

namespace kamata::v1 {

// `state` is the state loaded from the machine's image at the first call. Returns an empty string, or why no start block can be made.
inline std::string startBlockFromFirstCall(TreeMachine& machine, const sim::SimState& state, host::RaceStart& start, std::vector<std::uint8_t>& setupRecords) {
  if (state.words.frameWord == 0) return "the first call's frame word is 0";
  start.selection = selectionOf(machine.ram());
  machine.withCall([&](Call& call) {
    start.config = loadRaceConfig(call);
    for (std::uint32_t p = 0; p < sim::kPadCount; ++p)
      for (std::uint32_t i = 0; i < sim::kPadSetupBytes; ++i) setupRecords.push_back(call.readU8(kSetupBase + kSetupStride * p + i));
  });
  // The generator before the cars' sound's ten start draws (D722): the oracle's first call is 18 draws after the load's seed, 8 of the loader and 10 of the cars' sound, which a run
  // makes in its first tick. The start block holds what the load leaves (`libraryStateAfterLoad`), as a designed race starts from (`host::libraryRandomAtStart`), so one rule serves both.
  std::uint32_t loadFrame = 0;
  unsigned draws = 0;
  if (!findLoadFrame(state.libraryRandom, state.words.frameWord, loadFrame, draws)) return "no frame word seeds the generator to the first call's state";
  start.config.libraryRandom = load::libraryStateAfterLoad(start.selection.mode, loadFrame);
  start.seed = static_cast<std::uint16_t>(state.words.savedSeed);
  start.frameWordStart = state.words.frameWord - 1;
  return {};
}

}  // namespace kamata::v1
