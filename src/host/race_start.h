#pragma once
// How a replayed race starts (docs/formats/REPLAY.md 2.1): the menu's words that choose what the loader reads from the disc (`load::RaceSelection`), the words the
// set-up takes (`sim::RaceConfig`), the seed, the record at which the race's countdown starts (a check) and where the main loop's frame word starts. One block of 70 words, little endian,
// the first the count. The host holds it (D69): `src/core` holds the block as bytes, `src/sim` and `src/load` each know only their own half.
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/live_sound_steps.h"
#include "core/outcome.h"
#include "load/race_selection.h"
#include "sim/race_config.h"
#include "sim/race_run.h"

namespace kamata::host {

struct RaceStart {
  load::RaceSelection selection;
  sim::RaceConfig config;
  std::uint16_t seed = 0;            // the start of the game's first random stream (`savedSeed`)
  std::uint32_t introTicks = 0;      // the replay's record at which the race starts its countdown, as recorded. The simulation computes the end of the race-start flyover itself (sim/intro_stage.h); a replay whose number is not the computed one is refused (tick_step.cpp, D466). 0: the recording has no flyover
  std::uint32_t frameWordStart = 0;  // the main loop's frame word at the replay's first record; it counts one a record
  core::LiveSoundSteps soundSteps = core::kDefaultSoundSteps;   // the options' volume settings the race starts with (the bytes at 0x334380, effects, voice, music): the sound's tables are raised to them. Version 4's word 71
  bool extraChaseCamera = false;     // OURS: the view button has the extra chase camera (the player's `extra_chase_camera`, `sim::ViewRun::extraChaseCycle`): it changes the race, so the start holds it. Version 5's word 72
};

inline constexpr std::uint32_t kRaceStartWords = 70;
// A block with the volume steps (REPLAY.md 2.1): the 70 words and a 71st that packs the three steps, one byte each (effects lowest). The encoder writes it only when the steps are not the defaults, so a race at the defaults
// is the block it always was (70 words), and the decoder reads both: a block of 70 has the default steps.
inline constexpr std::uint32_t kRaceStartWordsWithSteps = 71;
// A block with the race's camera options (REPLAY.md 2.6, version 5): the 71 words (the steps' word too, the defaults' when they are) and a 72nd whose bit 0 is the extra chase camera; no other bit is set. Written only when an
// option is on, so a race with none is one of the blocks above.
inline constexpr std::uint32_t kRaceStartWordsWithCamera = 72;
inline constexpr std::uint32_t kExtraChaseCameraBit = 1;

std::vector<std::uint8_t> encodeRaceStart(const RaceStart& s);

// The names of the block's words after the count, in file order (the one list the encoder and the decoder walk: `kRaceStartWords - 1` of them): for tests and tools that point at a word.
std::vector<std::string> raceStartWordNames();

// Refuses a block of the wrong size or count, a direction word that is not 0 or 1, a seed that does not fit 16 bits.
core::Outcome<RaceStart> decodeRaceStart(std::span<const std::uint8_t> bytes);

// The host's input of tick `t` of a race that began as `start` says, given the controllers' samples: the frame word counting one a tick from the start block's.
sim::TickInput tickInput(const RaceStart& start, const sim::PadSamples& pads, std::uint64_t t);

}  // namespace kamata::host
