#pragma once
// The census of an oracle sound trace (docs/formats/ORACLE_SOUND.md 5): what kinds of exchange a run holds and how many, which the plan of K4 asks before anything is
// ported: what the game sends in the tick's batch and outside it, what it reads back, and where in a tick its sound functions run. Counts only; it changes nothing.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"

namespace kamata::oracle_import {

struct OracleSoundCensus {
  std::uint64_t ticks = 0;
  std::uint64_t batches = 0;                 // calls of number 0xFFFE
  std::uint64_t ticksWithBatch = 0;
  std::uint64_t mostBatchesInATick = 0;
  std::map<std::uint32_t, std::uint64_t> batchCommands;    // by command number, over every batch
  std::map<std::uint32_t, std::uint64_t> blockingCalls;    // calls outside the batch, by number: the ones whose reply the game waits for ...
  std::map<std::uint32_t, std::uint64_t> noWaitCalls;      // ... and the ones it does not (the batch itself is not counted here)
  std::uint64_t ticksWithCallsOutsideBatch = 0;
  std::uint64_t blockingReplyBytes = 0;      // read-backs: the bytes of the blocking calls' replies ...
  std::uint64_t asyncReplies = 0;            // ... the no-wait calls' replies delivered ...
  std::uint64_t asyncReplyBytes = 0;
  std::map<std::uint32_t, std::uint64_t> callbacks;        // ... the driver's callbacks, by type ...
  std::uint64_t driverWrites = 0;            // ... and the driver's writes where the game reads
  std::uint64_t driverWriteBytes = 0;
  std::uint64_t guestWrites = 0;             // the game's writes of bank and stream data
  std::uint64_t guestWriteBytes = 0;
  std::map<std::uint32_t, std::uint64_t> marks;            // entries into each marked function
  std::map<std::uint32_t, std::uint64_t> entryStates;      // the states captured at the entry of each function (version 2), by its address
  std::uint64_t entryStateBytes = 0;                       // ... and the bytes of their regions
  std::map<std::uint32_t, std::uint64_t> exitStates;       // the states captured before the cars' sound calls the flush (version 3), by the function's address
  std::uint64_t exitStateBytes = 0;
  std::map<std::uint32_t, std::uint64_t> entryArguments;   // the entries recorded with their arguments (version 3), by the function's address
  std::map<std::uint32_t, std::uint64_t> returns;          // the returns recorded (version 3), by the function's address
  std::map<std::string, std::uint64_t> tickShapes;         // the order of a tick's records as a line of letters (docs/formats/ORACLE_SOUND.md 5), and how many ticks have it
  std::vector<std::string> problems;         // a batch that cannot be cut, with its tick
};

// Counts every record of the trace, the ones after the last tick end included (they are no tick and have no shape).
OracleSoundCensus censusOracleSound(const OracleSoundTrace& trace);

}  // namespace kamata::oracle_import
