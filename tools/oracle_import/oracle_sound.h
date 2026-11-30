#pragma once
// Reader for the oracle's sound trace (docs/formats/ORACLE_SOUND.md): every exchange between the game and its sound driver in the order the game made them, cut into
// ticks. The reader keeps every record as it is; what the records mean (the batch's commands, the read-backs) is `oracle_sound_census.h`'s and, for V4, the
// translator's.
#include <array>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "core/outcome.h"

namespace kamata::oracle_import {

// The game entered one of the marked functions (the update tree's root, the main loop's sound functions).
struct OracleSoundMark {
  std::uint32_t address = 0;
};

// A call to the driver. A blocking call (`asyncId` 0) carries its reply; a no-wait call's reply comes later as an `OracleSoundAsyncReply` with the same id.
struct OracleSoundCall {
  std::uint64_t cycle = 0;        // the sound processor's cycle (36.864 MHz) at the call
  std::uint32_t function = 0;     // the call's number (0xFFFE: the tick's batch)
  std::uint32_t mode = 0;         // bit 0: no-wait
  std::uint64_t asyncId = 0;
  std::vector<std::uint8_t> sent;
  std::uint32_t replyCapacity = 0;  // the bytes the game gave for the reply
  std::vector<std::uint8_t> reply;  // empty for a no-wait call
};

struct OracleSoundAsyncReply {
  std::uint64_t asyncId = 0;
  std::uint64_t doneCycle = 0;       // when the driver finished the call
  std::uint64_t deliveredCycle = 0;  // when the game got the reply
  std::vector<std::uint8_t> bytes;
};

// A callback of the driver into the game: its three words.
struct OracleSoundCallback {
  std::uint64_t raisedCycle = 0;
  std::uint64_t deliveredCycle = 0;
  std::uint32_t type = 0, a1 = 0, a2 = 0;
};

// Bytes written to the sound processor's memory: by the game (bank and stream data) or by the driver where the game reads them. A write longer than the trace's
// inline limit is its hash, its size and its first bytes.
struct OracleSoundWrite {
  bool byDriver = false;
  std::uint64_t cycle = 0;
  std::uint32_t address = 0;
  std::uint32_t size = 0;
  std::uint64_t hash = 0;  // FNV-1a of all `size` bytes
  std::vector<std::uint8_t> firstBytes;
};

// A stretch of the game's memory, as it was at the entry of a function.
struct OracleSoundRegion {
  std::uint32_t address = 0;
  std::vector<std::uint8_t> bytes;
};

// What a function of the game read, captured as it was called: the function's address and the regions of memory it works from (version 2). The oracle writes one at each
// entry of the sound flush `0x294F08`.
struct OracleSoundEntryState {
  std::uint32_t function = 0;
  std::vector<OracleSoundRegion> regions;
};

// The same regions as they were when the cars' sound (0x29F990) had done its work and was about to call the flush: what it wrote (version 3). The oracle writes one before each
// entry of the flush that comes from `0x29F990` (the loader's own calls of the flush have none).
struct OracleSoundExitState {
  std::uint32_t function = 0;
  std::vector<OracleSoundRegion> regions;
};

// The game entered a function with arguments the trace keeps (version 3): the return address and the eight registers that carry them (a0 to a3, t0 to t3), low words.
struct OracleSoundEntryArguments {
  std::uint32_t function = 0;
  std::uint32_t returnAddress = 0;
  std::array<std::uint32_t, 8> arguments{};
};

// The game came back from a function (version 3): the update tree, when the dispatcher reached the root's return address.
struct OracleSoundReturn {
  std::uint32_t function = 0;
};

using OracleSoundRecord = std::variant<OracleSoundMark, OracleSoundCall, OracleSoundAsyncReply, OracleSoundCallback, OracleSoundWrite, OracleSoundEntryState, OracleSoundExitState,
                                       OracleSoundEntryArguments, OracleSoundReturn>;

// A tick: what happened up to its end, in order.
struct OracleSoundTick {
  std::uint32_t counter = 0;    // the game's tick counter at the end of the tick
  std::uint64_t endCycle = 0;
  std::vector<OracleSoundRecord> records;
};

struct OracleSoundTrace {
  std::uint32_t inlineLimit = 0;
  std::vector<OracleSoundTick> ticks;
  std::vector<OracleSoundRecord> afterLastTick;  // records after the last tick end (a run stopped inside a tick)
  std::uint64_t traceHash = 0;                   // the trailer, verified against the bytes
};

// Reads versions 1 to 3. Refuses a wrong magic, an unknown version or record kind, a truncated record, a write whose inline bytes exceed the limit or its size, and a trailer that does not
// match the bytes. Never guesses.
core::Outcome<OracleSoundTrace> parseOracleSoundTrace(std::span<const std::uint8_t> bytes);

}  // namespace kamata::oracle_import
