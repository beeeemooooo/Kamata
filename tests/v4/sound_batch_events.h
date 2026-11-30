#pragma once
// V4's translator (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 4, 6): the driver's batch of one tick put in the neutral form the simulation's flush speaks, a list of
// `sim::SoundEvent`s by meaning, so that the two can be compared event by event. This is the one place that knows the driver's encoding for voices, reverb and master volume
// (the commands' numbers, the masks split by core, the 16-word record of a voice); nothing under `src` does (D602). It fails on what it does not know: a command with no
// meaning here, a record field it has no event for, a voice mask of more than one bit; a translator that skipped them would agree with anything.
//
// Streams (the stream transfer commands) are Q4's: they are counted and left out, and `streamCommands` says how many.
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "core/outcome.h"
#include "core/sample_ref.h"
#include "oracle_import/oracle_sound_batch.h"
#include "sim/sound_event.h"

namespace kamata::v4 {

// What a sample's place in the sound memory is called. The game's records hold the place; the simulation holds a `SampleRef` (K4_PLAN decision 3).
using SampleOfAddress = std::function<core::SampleRef(std::uint32_t address)>;

// The reading a state loaded from an image (the V1 loader) has: the four bytes of the address are the reference's, bank first (tests/v1/thunks/sound_map.h).
core::SampleRef sampleKeptAsAddress(std::uint32_t address);

struct TranslatedBatch {
  std::vector<sim::SoundEvent> events;
  std::map<std::string, std::uint32_t> counts;  // commands by what they say: "voice fields", "key", "reverb voices", "reverb depth", "reverb mode", "master volume"
  std::uint32_t streamCommands = 0;             // the stream transfers: not compared yet (Q4)
  std::uint32_t keyStatusAsks = 0;              // the asks for the voices' state: what comes back is the input of the next tick
};

// The commands of one batch, in order. The events are in the order the flush makes them (the batch keeps it), the masks expanded to one event a voice, ascending.
core::Outcome<TranslatedBatch> translateSoundBatch(std::span<const oracle_import::SoundBatchCommand> commands, const SampleOfAddress& sampleOf);

// The same for the bytes of a batch (`splitSoundBatch` first).
core::Outcome<TranslatedBatch> translateSoundBatchBytes(std::span<const std::uint8_t> sent, const SampleOfAddress& sampleOf);

// Two lists of events as text, one line each, and the first line where they differ ("" when they are equal): what a test prints for a failure.
std::string firstDifference(std::span<const sim::SoundEvent> expected, std::span<const sim::SoundEvent> actual);
std::string describe(const sim::SoundEvent& event);

}  // namespace kamata::v4
