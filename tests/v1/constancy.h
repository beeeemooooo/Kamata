#pragma once
// Which fields of the recorded states never change (K2 gate, D18 of the register): for the fields the maps call `External` or `Data`, the bytes of every
// record at every tick of a recording are compared with those of the first tick. A field that is the same in every record and every tick is a candidate
// for `SimData` (what the set-up wrote once and nothing in the race touches); one that changes is state of the race, or an input, and stays.
// Test tool: it reads the oracle's recorded states and models nothing.
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "state_walk.h"

namespace kamata::v1 {

class Constancy {
 public:
  // The fields of `state` (one tick). The first call fixes the order of the fields; the later ones compare against it.
  void observe(const sim::SimState& state, std::uint32_t tick) {
    std::size_t index = 0;
    walkMappedRecords(state, state, state, [&](const auto& record, const auto&, const auto&, const auto& map, const std::string& label, Scope) {
      const auto* bytes = reinterpret_cast<const std::uint8_t*>(&record);
      for (const FieldEntry& f : map) {
        if (f.kind != FieldClass::External && f.kind != FieldClass::Data) continue;
        if (first_) {
          Slot slot;
          slot.kind = labelKey(label) + " " + (f.group != nullptr ? std::string(f.group) + "[] " : std::string()) + f.name;
          slot.external = f.kind == FieldClass::External;
          slot.first.assign(bytes + f.memberOffset, bytes + f.memberOffset + f.bytes);
          slots_.push_back(std::move(slot));
        } else {
          Slot& slot = slots_[index];
          if (!slot.changed && std::memcmp(slot.first.data(), bytes + f.memberOffset, f.bytes) != 0) {
            slot.changed = true;
            slot.firstChange = tick;
          }
        }
        ++index;
      }
    });
    first_ = false;
  }

  struct Summary {
    std::string field;  // "car footprint[]" style, the numbers of records left out
    bool external = false;
    unsigned records = 0, changing = 0;
    std::uint32_t firstChange = 0;  // the earliest tick any record of this field changed
  };

  // One line per field: how many of its records (cars, wheels) changed during the recording.
  std::vector<Summary> summary() const {
    std::map<std::string, Summary> by;
    for (const Slot& slot : slots_) {
      Summary& s = by[slot.kind];
      s.field = slot.kind;
      s.external = slot.external;
      ++s.records;
      if (slot.changed) {
        if (s.changing++ == 0 || slot.firstChange < s.firstChange) s.firstChange = slot.firstChange;
      }
    }
    std::vector<Summary> out;
    for (auto& [key, s] : by) out.push_back(std::move(s));
    return out;
  }

 private:
  struct Slot {
    std::string kind;
    bool external = false;
    std::vector<std::uint8_t> first;
    bool changed = false;
    std::uint32_t firstChange = 0;
  };
  std::vector<Slot> slots_;
  bool first_ = true;
};

}  // namespace kamata::v1
