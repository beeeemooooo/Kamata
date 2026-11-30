#pragma once
// Reader for the oracle's tree snapshots (docs/formats/ORACLE_TREE.md): the RAM, scratchpad and registers at the entry
// of one call of the update tree and the RAM, scratchpad and float events at its exit. The V1 lockstep test reads a
// file call by call; a TreeReader holds the running RAM and scratchpad, so memory is one image, not one per call.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/outcome.h"

namespace kamata::oracle_import {

inline constexpr std::size_t kTreeRegisterImageBytes = 1406;

struct TreeEvent {
  std::uint32_t rule = 0;  // the oracle's Rule enumeration (ORACLE_TREE.md section 4)
  std::uint64_t site = 0;  // offset from the oracle's image base: resolve with that run's linker map
  std::uint32_t lanes = 0;
};

enum class TreeRecordKind : std::uint32_t { Entry = 0, Exit = 1 };

struct TreeRecord {
  TreeRecordKind kind = TreeRecordKind::Entry;
  std::uint32_t tick = 0;     // index of the tick record the call belongs to
  std::uint32_t counter = 0;  // the game's tick counter as the call saw it (entry only)
  std::span<const std::uint8_t> registers;  // entry only: kTreeRegisterImageBytes
  std::vector<TreeEvent> events;            // exit only
};

class TreeReader {
 public:
  // The whole file is held by the caller. Checks the magic, the version, the sizes and the trailer hash.
  static core::Outcome<TreeReader> open(std::span<const std::uint8_t> file);

  // Applies the next record's deltas and fills `out`. Returns false at the trailer; ok() tells whether it was the end
  // or a failure (message in error()).
  bool next(TreeRecord& out);
  bool ok() const { return error_.empty(); }
  const std::string& error() const { return error_; }

  // RAM and scratchpad as of the record last returned.
  std::span<const std::uint8_t> ram() const { return ram_; }
  std::span<const std::uint8_t> scratchpad() const { return scratch_; }

 private:
  std::span<const std::uint8_t> body_;  // the records, without the header and the trailer
  std::size_t pos_ = 0;
  std::vector<std::uint8_t> ram_, scratch_;
  std::string error_;
};

}  // namespace kamata::oracle_import
