#pragma once
// The oracle's delta trace (docs/formats/ORACLE_TRACE.md, data mode 2) replayed one tick at a time onto a zeroed 32 MiB image, for the V4 lockstep tests (camera_lockstep, select_lockstep).
// A range the trace does not dump stays zero. The trace is read by `oracle_import::OracleTraceReader`, the one checked reader (D70), so a damaged or truncated file is refused here as everywhere. Test code only.
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "oracle_import/oracle_trace.h"

namespace kamata::v4 {

constexpr std::uint32_t kRamBytes = 32u * 1024u * 1024u;
constexpr std::uint32_t kScratchpadBytes = 16u * 1024u;
constexpr std::uint32_t kScratchpadBase = 0x70000000u;   // where the oracle's ranges (and the game's work record pointer) see the scratchpad

// The oracle's RAM as the trace's deltas leave it, one tick at a time. A range the trace does not dump stays zero.
class TraceImage {
 public:
  bool open(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      error = "cannot open " + path;
      return false;
    }
    file_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    auto opened = oracle_import::OracleTraceReader::open(file_);
    if (!opened.ok()) {
      error = opened.error;
      return false;
    }
    if (opened.value.dataMode() != 2) {
      error = "the trace is not a delta trace (data mode 2)";
      return false;
    }
    for (const oracle_import::OracleRange& range : opened.value.ranges()) {
      if (range.address >= kScratchpadBase && range.address - kScratchpadBase + std::uint64_t{range.length} > kScratchpadBytes) {
        error = "a scratchpad range lies outside the scratchpad";
        return false;
      }
    }
    traceHash_ = opened.value.traceHash();
    reader_.emplace(std::move(opened.value));
    ram_.assign(kRamBytes, 0);
    scratchpad_.assign(kScratchpadBytes, 0);
    return true;
  }

  // Applies the next tick's deltas; false at the end (or when the trace is damaged: `problem()` is then not empty). `counter` is the game's own tick counter after the tick.
  bool next(std::uint32_t& counter) {
    oracle_import::OracleTick tick;
    const auto more = reader_->next(tick, [this](const oracle_import::OracleRun& run) { apply(run); });
    if (!more.ok()) {
      problem_ = more.error;
      return false;
    }
    if (!more.value) return false;
    counter = tick.tick;
    return true;
  }
  const std::string& problem() const { return problem_; }

  std::uint32_t read32(std::uint32_t address) const {
    std::uint32_t v;
    if (address >= kScratchpadBase && address - kScratchpadBase <= kScratchpadBytes - 4) {   // the scratchpad (0x70000000 ..): the words of a range the trace dumps there
      std::memcpy(&v, scratchpad_.data() + (address - kScratchpadBase), 4);
      return v;
    }
    const std::uint32_t at = address & (kRamBytes - 1);
    std::memcpy(&v, ram_.data() + (at <= kRamBytes - 4 ? at : kRamBytes - 4), 4);   // the last word of the image at most
    return v;
  }
  std::uint64_t traceHash() const { return traceHash_; }

  // The whole image, for the loaders that read a record out of it (`v1::loadState`): the RAM as the deltas leave it and the scratchpad (zero but for the ranges a trace dumps at 0x70000000 up, e.g. k6-camview's work record).
  std::span<std::uint8_t> ram() { return ram_; }
  std::span<std::uint8_t> scratchpad() { return scratchpad_; }

 private:
  void apply(const oracle_import::OracleRun& run) {
    const std::uint32_t address = reader_->ranges()[run.range].address;
    if (address >= kScratchpadBase) {   // a range in the scratchpad (the oracle maps 0x70000000 up to it): kept apart, not folded into the RAM image by the mask
      std::memcpy(scratchpad_.data() + (address - kScratchpadBase + run.offset), run.bytes.data(), run.bytes.size());
    } else {
      std::memcpy(ram_.data() + ((address + run.offset) & (kRamBytes - 1)), run.bytes.data(), run.bytes.size());
    }
  }

  std::vector<std::uint8_t> file_;
  std::optional<oracle_import::OracleTraceReader> reader_;
  std::vector<std::uint8_t> ram_;
  std::vector<std::uint8_t> scratchpad_;
  std::uint64_t traceHash_ = 0;
  std::string problem_;
};

}  // namespace kamata::v4
