#pragma once
// Reader for the oracle's tick trace (docs/formats/ORACLE_TRACE.md). It keeps what the pad map needs and the hashes;
// the dumped bytes are checked for structure and skipped, because reading them is the V1 test's job (K1).
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::oracle_import {

struct OraclePadRead {
  std::uint64_t cycle = 0;  // 0: the game did not read this port in the tick
  std::uint32_t buttons = 0;
};

struct OracleTick {
  std::uint32_t tick = 0;
  std::uint32_t tree_calls = 0;
  std::uint64_t starts = 0;
  std::uint64_t vblank_cycle = 0;
  std::uint64_t end_cycle = 0;
  OraclePadRead pad[2];
  std::uint64_t payload_hash = 0;
};

struct OracleRange {
  std::uint32_t address = 0;
  std::uint32_t length = 0;
};

struct OracleTrace {
  std::uint32_t data_mode = 0;  // 0 hash only, 1 full, 2 delta
  std::vector<OracleRange> ranges;
  std::vector<OracleTick> ticks;
  std::uint64_t trace_hash = 0;  // the trailer, verified against the bytes
};

// One run of the bytes a tick dumps: a range's whole bytes (data mode 1) or one delta run inside it (data mode 2). `bytes` points into the trace's own bytes.
struct OracleRun {
  std::uint32_t range = 0;   // the index in `OracleTraceReader::ranges()`
  std::uint32_t offset = 0;  // from the range's start (0 in data mode 1)
  std::span<const std::uint8_t> bytes;
};
using OracleRunSink = std::function<void(const OracleRun&)>;

// The one checked reader of the oracle's tick trace (D70): the header, the checksum, the ranges and the ticks one at a time, each tick's runs handed to a sink in the order the file holds them. `parseOracleTrace`,
// the V1 and V4 lockstep tests' memory images and the census tools are built on it, so that a trace is read the same way, and refused the same way, by all of them. It refuses what `parseOracleTrace` does (below), never guesses,
// and holds no copy of the bytes (they must outlive it).
class OracleTraceReader {
 public:
  // The bytes must outlive the reader, which keeps a view of them; a temporary vector would die before `next` reads it, so that is refused at compile time.
  static core::Outcome<OracleTraceReader> open(std::span<const std::uint8_t> bytes);
  static core::Outcome<OracleTraceReader> open(std::vector<std::uint8_t>&&) = delete;

  std::uint32_t dataMode() const { return dataMode_; }  // 0 hash only, 1 full, 2 delta
  const std::vector<OracleRange>& ranges() const { return ranges_; }
  std::uint64_t traceHash() const { return traceHash_; }  // the trailer, verified against the bytes by `open`
  std::size_t ticksRead() const { return ticks_; }

  // Reads the next tick's record into `tick` and gives each of its runs to `sink` (none in data mode 0). True after a tick, false at the end of the trace; a failure says what is wrong and in which record.
  core::Outcome<bool> next(OracleTick& tick, const OracleRunSink& sink = {});

 private:
  std::span<const std::uint8_t> body_;  // the file without its trailer
  std::size_t at_ = 0;
  std::uint32_t dataMode_ = 0;
  std::vector<OracleRange> ranges_;
  std::uint64_t traceHash_ = 0;
  std::size_t ticks_ = 0;
};

// The bytes of every range as the ticks read so far leave them (zero before a range's first dump): what the census tools digest and compare (`tools/census/draw`). The runs of a reader of the same ranges are applied with `apply`.
class OracleRangeImage {
 public:
  explicit OracleRangeImage(const std::vector<OracleRange>& ranges);
  void apply(const OracleRun& run);
  const std::vector<std::uint8_t>& range(std::size_t index) const { return bytes_[index]; }
  std::size_t rangeCount() const { return bytes_.size(); }

 private:
  std::vector<std::vector<std::uint8_t>> bytes_;
};

// Refuses a wrong magic, an unknown version or data mode, a delta that runs past its range, a truncated record and a
// trailer that does not match the bytes. Never guesses.
core::Outcome<OracleTrace> parseOracleTrace(std::span<const std::uint8_t> bytes);

}  // namespace kamata::oracle_import
