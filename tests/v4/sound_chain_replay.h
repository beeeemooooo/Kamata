#pragma once
// V4 of the chain from the cars' sound to the driver's batch (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.7): what `sim::step` hands the driver in a tick is the cars' sound's
// output run through the flush. Here, for every tick with the update tree that holds an entry of 0x29F990, the port's `stepCarSoundTick` is run from that entry (car_sound_entry_step.h)
// and its output is put over the memory the flush entry of the same tick holds, in the bytes the entry held or the step changed (the others are the game's: the entry does not give
// them); the port's flush then runs from that memory (sound_flush_replay.h) and its events are compared with the batch the game sends at the next flush entry. So the voices the flush
// finds are the port's own, not the oracle's, wherever the port models them; a byte of the voice block the port gets wrong shows as a different event, at its tick.
#include <cstdint>
#include <string>

#include "oracle_import/oracle_sound.h"
#include "sim/sim_data.h"
#include "v4/sound_flush_replay.h"

namespace kamata::v4 {

enum class ChainMutation {
  None,
  CarPosition,      // one bit of the first car's position at the first window with a car that sounds (the input of the cars' sound)
  VoiceBlockBytes,  // the lowest bit of every voice-block byte the port's step gave, in the first tick where the cars' sound wrote the voice block (the output the flush reads)
};

struct ChainReplayResult {
  FlushReplayResult flush;                   // the batches, the events by kind and the differences (the first: tick and event); its `entries` counts every flush entry
  std::uint32_t chainedEntries = 0;          // the flush entries run over the port's own cars' sound output
  std::uint32_t plainEntries = 0;            // the others (the game's loading, the driver's wait): run from the game's bytes as `v4_sound_flush` does
  std::uint32_t refusedCars = 0;             // an entry the port's cars' sound refused (a fault)
  std::uint32_t carsLoaderNotes = 0;
  std::uint64_t bytesFromPort = 0;           // bytes of the flush entries' records that the port's step gave (the entry held them or the step changed them)
  std::uint64_t bytesFromPortDiffering = 0;  // ... of which differ from the game's (0 when the cars' sound is equal: V4 of the cars' sound)
  std::uint64_t voiceBlockBytesFromPort = 0;
  std::uint64_t voiceBlockBytesChanged = 0;  // those in the voice block that the step changed from its own entry's
  bool mutationApplied = false;
  std::string error;
};

ChainReplayResult replayChainOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData& real, ChainMutation mutation);

}  // namespace kamata::v4
