#pragma once
// The hash of a state without the fields register row D18 moved from `SimState` to `SimData` (the car's body: simstate.md 7.14), and independent of the car
// record's layout.
//
// `v1_free_run --constancy` showed (BASELINES.md, "K2 gate, D18 step 1") that these fields of a car were the same in every record at every tick of both whole
// races: what the set-up wrote once from the specification and the car's model, and nothing in the race touches. Moving them out of `SimState` changed the
// full `stateHash` (the record is smaller), so the replay hash could not say the move kept the race: this hash does, because it never depended on them: it is
// made field by field in the order of the car's map, and the moved fields are in no map of the car now. The values it was first recorded with, before any field
// moved, are the values it has had after each step (BASELINES.md, "K2 gate, D18 step 3"). The moved values are checked apart (`v1_load`: they equal what the
// set-up wrote). Test tool.
#include <cstdint>
#include <cstring>
#include <memory>

#include "core/hash.h"
#include "sim/sim_state.h"
#include "state_walk.h"

namespace kamata::v1 {

// A hash of `state` that does not depend on where the car record keeps its fields: every member of the aggregate but the cars by its own bytes, and each car
// field by field in the order of the car's map (a `sim::stateHash` over the whole aggregate changes with the record's size).
inline std::uint64_t stateHashWithout(const sim::SimState& state) {
  std::uint64_t h = core::kFnvOffset;
  const auto bytes = [&h](const auto& member) { h = core::fnv1a64(&member, sizeof member, h); };
  bytes(state.race);
  bytes(state.words);
  bytes(state.status);
  bytes(state.playerSounds);
  bytes(state.playerSeconds);
  bytes(state.pads);
  bytes(state.sound);
  bytes(state.libraryRandom);
  bytes(state.facts);
  bytes(state.end);
  bytes(state.raceLeft);
  bytes(state.intro);
  for (const sim::Car& car : state.cars) {
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&car);
    for (const FieldEntry& f : kCarMap) h = core::fnv1a64(raw + f.memberOffset, f.bytes, h);
  }
  return h;
}

}  // namespace kamata::v1
