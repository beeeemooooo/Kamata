#pragma once
// A record of `src/sim` read once from the original's block at an address and stored back by what changed (simstate.md 7.2, 7.3): the form a
// stage uses for a record that the original passes by address. `flush()` stores what changed since the last flush or reload (before a call of
// another function of the tree, and at the end), `reload()` reads it again (after one).
#include <cstdint>

#include "field_map.h"
#include "record_io.h"

namespace kamata::v1 {

template <class Record, const auto& Map>
class RecordAt {
 public:
  RecordAt(Call& call, std::uint32_t address) : call_(call), address_(address) { reload(); }

  Record& record() { return now_; }
  std::uint32_t address() const { return address_; }

  void flush() {
    writeChanges(call_, address_, before_, now_, Map);
    before_ = now_;
  }
  void reload() { now_ = before_ = readRecord<Record>(call_, address_, Map); }

 private:
  Call& call_;
  std::uint32_t address_;
  Record now_, before_;
};

}  // namespace kamata::v1
