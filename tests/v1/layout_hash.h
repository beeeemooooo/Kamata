#pragma once
// The replay hash that does not depend on the layout of the state's records (K3 S2, ARCHITECTURE.md "the K3a rules"): every field of every mapped record,
// by its own bytes, in the order of the map, and the few members no map covers by their bytes (the maps cover the whole of a record and its members one by one,
// so a record that grows a member the baseline did not have, or whose members move, keeps the hash as long as the baseline's fields keep their values).
// `stateHash` (sim_state.h) hashes the aggregate's bytes, so it changes whenever a record's size does; `stateHashWithout` (moved_fields.h) does the same for the
// cars alone. This one is for every record. A field a pull request adds may be left out with `skip` when the race the hash is of never gives it a value (a field of the pause, in a race that never
// pauses: its bytes would move the stored number and say nothing about the baseline's fields); the pull request says so where it skips, and the field is pinned by the tests of the code that sets it. Test tool.
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>

#include "core/hash.h"
#include "sim/sim_state.h"
#include "state_walk.h"

namespace kamata::v1 {

// Which fields a hash leaves out: `skip(record label, field name)` is true for a field that must not be in it. The label is the walker's ("car 3", "race"), the
// name the map's (`lap`, `wheels[].pull`). The members no map covers are asked for under the label "unmapped" and their member's name (`libraryRandom`,
// `particles.cursors`, `facts.trailLevels`, `sound.handles`, `sound.course`).
using FieldFilter = std::function<bool(std::string_view label, std::string_view field)>;

inline std::uint64_t layoutIndependentHash(const sim::SimState& state, const FieldFilter& skip = nullptr) {
  std::uint64_t h = core::kFnvOffset;
  walkMappedRecords(state, state, state, [&](const auto& record, const auto&, const auto&, const auto& map, const std::string& label, Scope) {
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&record);
    for (const FieldEntry& f : map) {
      if (skip && skip(label, f.name)) continue;
      h = core::fnv1a64(raw + f.memberOffset, f.bytes, h);
    }
  });
  const auto bytes = [&](std::string_view name, const auto& member) {
    if (!skip || !skip("unmapped", name)) h = core::fnv1a64(&member, sizeof member, h);
  };
  bytes("libraryRandom", state.libraryRandom);
  bytes("particles.cursors", state.particles.cursors);
  bytes("facts.trailLevels", state.facts.trailLevels);
  bytes("sound.handles", state.sound.handles);
  bytes("sound.course", state.sound.course);
  return h;
}

}  // namespace kamata::v1
