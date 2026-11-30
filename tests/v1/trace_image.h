#pragma once
// The oracle's memory image as a full-state tick trace gives it (K6 M0): the first call of a tree recording is the base (all of RAM, the scratchpad and the registers),
// and each tick of the trace (`ticks.kotk`, delta mode, docs/formats/ORACLE_TRACE.md) overwrites the bytes of its ranges. After `next()` the machine holds the base with the
// ranges as the oracle had them at the END of the tick named by `tick`; every byte outside the ranges is the base's (not refreshed: `uncovered` tools name what that
// leaves). The tools v1_trace_lockstep and v1_replay_from_trace are built on it. Test tool.
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "oracle_import/oracle_trace.h"
#include "oracle_import/oracle_tree.h"
#include "sim_image.h"
#include "tree_machine.h"

namespace kamata::v1 {

struct TraceRange {
  std::uint32_t address = 0, length = 0;
};

class TraceImage {
 public:
  // `trace` and `tree` are whole files, which must outlive the object. Returns an empty string on success, else the reason.
  std::string open(const std::vector<std::uint8_t>& trace, const std::vector<std::uint8_t>& tree) {
    using oracle_import::TreeRecordKind;
    auto opened = oracle_import::TreeReader::open(tree);
    if (!opened.ok()) return "tree recording: " + opened.error;
    reader_.emplace(std::move(opened.value));
    oracle_import::TreeRecord record;
    bool loaded = false;
    while (!loaded && reader_->next(record)) {
      if (record.kind != TreeRecordKind::Entry) continue;
      const char* why = nullptr;
      if (!machine_.loadEntry(reader_->ram(), reader_->scratchpad(), record.registers, &why)) return std::string("tree recording: ") + why;
      baseTick_ = record.counter;
      loaded = true;
    }
    if (!loaded) return "tree recording: no entry call";
    auto traceOpened = oracle_import::OracleTraceReader::open(trace);   // the one checked reader (D70): the magic, the version, the checksum, the ranges
    if (!traceOpened.ok()) return traceOpened.error;
    if (traceOpened.value.dataMode() != 2) return "the trace is not a delta trace";
    for (const oracle_import::OracleRange& r : traceOpened.value.ranges()) ranges_.push_back({r.address, r.length});
    trace_.emplace(std::move(traceOpened.value));
    return std::string();
  }

  // The next tick: false at the end of the trace; `error()` says whether it ended by damage.
  bool next() {
    oracle_import::OracleTick record;
    const auto more = trace_->next(record, [this](const oracle_import::OracleRun& run) {
      std::memcpy(machine_.mutableRam().data() + ranges_[run.range].address + run.offset, run.bytes.data(), run.bytes.size());
    });
    if (!more.ok()) {
      error_ = more.error;
      return false;
    }
    if (!more.value) return false;
    tick_ = record.tick;
    treeCalls_ = record.tree_calls;
    return true;
  }

  TreeMachine& machine() { return machine_; }
  ImageMemory memory() { return {machine_.mutableRam(), machine_.mutableScratchpad()}; }
  std::uint32_t tick() const { return tick_; }
  std::uint32_t treeCalls() const { return treeCalls_; }
  std::uint32_t baseTick() const { return baseTick_; }  // the oracle's tick counter of the base image's call
  const std::vector<TraceRange>& ranges() const { return ranges_; }
  const std::string& error() const { return error_; }

 private:
  std::optional<oracle_import::TreeReader> reader_;
  TreeMachine machine_;
  std::optional<oracle_import::OracleTraceReader> trace_;
  std::vector<TraceRange> ranges_;
  std::uint32_t tick_ = 0, treeCalls_ = 0, baseTick_ = 0;
  std::string error_;
};

}  // namespace kamata::v1
