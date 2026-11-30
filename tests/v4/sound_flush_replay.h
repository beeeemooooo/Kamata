#pragma once
// V4's comparison of the sound flush with the oracle (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 2 and 6): every entry of `0x294F08` in the trace holds the memory the flush reads;
// the simulation's flush is run from it (the state is made by the same loader V0 uses), its events are collected until the next batch of the driver is sent, and that batch,
// translated into events (`sound_batch_events.h`), is what they must equal. The batch holds what the flushes since the last batch put in the buffer, so the pairing needs no
// tick arithmetic: the entries between two batch calls, in the order the game made them, against the later call.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "sim/sim_data.h"
#include "v4/captured_image.h"

namespace kamata::v4 {

// What a caller may do to the replay: see every entry record of the trace (in order, before the flush entry of the same tick) and change the memory laid for a flush entry before the
// port's flush is run from it. The chain of V4 (sound_chain_replay.h) puts the port's own cars' sound output over the game's bytes there.
struct FlushReplayHooks {
  std::function<void(const oracle_import::OracleSoundEntryState& entry, std::uint32_t tick)> seen;
  std::function<void(CapturedImage& image, const oracle_import::OracleSoundEntryState& flushEntry, std::uint32_t tick)> adjust;
};

struct FlushReplayResult {
  std::uint32_t entries = 0;                    // the entries of the flush replayed
  std::uint32_t batches = 0;                    // the batches compared
  std::uint32_t batchesWithEvents = 0;          // ... of which the batch holds at least one event that is compared
  std::uint32_t entriesWithoutBatch = 0;        // the entries after the last batch: not compared
  std::uint32_t differingBatches = 0;
  std::uint32_t refusedByPort = 0;              // an entry the port's flush refused (a fault)
  std::uint32_t loaderNotes = 0;                // entries for which the state loader reported something: the capture does not give a record it should
  std::uint32_t driverOffEntries = 0;           // entries with the driver off: the flush does nothing there and its batch is empty
  std::uint32_t eventsDroppedWithDriverOff = 0; // events an earlier flush made that the batch of a driver-off entry did not carry
  std::uint32_t stopAlls = 0;                   // the game's key-offs of both cores whose masks equal the port's `silenceUnlockedVoices` from the state of the flush entry before them (0x2965D8)
  std::uint32_t batchesAfterStopAll = 0;        // the batches after a stop-all, each compared with the empty batch the port gives (D669, D684)
  std::vector<std::string> stopAllBatches;      // each batch after a stop-all: the tick and the events dropped
  std::uint32_t eventsDroppedByStopAll = 0;     // the events the flush before it made, which the port drops with the commands
  // With the sound loader's tables (`real` below): the sound memory's addresses the captured groups hold, each learned as the `SampleRef` of the loader's group of the same number
  // (a group the loader does not make, the cars' engines, keeps the address in both the state and the batch), and the sample fields compared as references and as addresses.
  std::uint32_t addressesMapped = 0;            // distinct addresses learned
  std::uint32_t mapConflicts = 0;               // an address the loader's groups name as two samples (must be 0)
  std::uint32_t sampleEventsReal = 0;           // equal voice events whose sample is a reference the loader made
  std::uint32_t sampleEventsAddress = 0;        // ... and whose sample is an address kept as it is
  std::map<std::string, std::uint32_t> events;  // the events compared (in batches that are equal), by kind
  std::vector<std::string> differences;         // the first ones, with the tick
  std::vector<std::string> notes;               // the first loader notes and refusals
  std::string error;                            // the trace cannot be replayed at all (a region outside the memory)
};

// `real`, when given, is the sound loader's tables for the race the trace holds: the samples are then compared as references, not as the game's addresses.
FlushReplayResult replayFlushOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData* real = nullptr, const FlushReplayHooks* hooks = nullptr);

}  // namespace kamata::v4
