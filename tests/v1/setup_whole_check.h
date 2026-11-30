#pragma once
// `sim::setup` against the game's own state at the first call of the update tree of a recording (docs/behaviour/setup-and-seed.md 9.5, 12.6).
//
// What the recordings hold (observed): the first call a recording holds is the second tick of the race, not the first. The demo's entry has the cars one tick
// into their settling (height 0.01 under the placement's, speed 0.6533, the matrices turned) and the owner's race's has its frame counter at 1; both have the
// frame word of the main loop equal to the recording's name (4602, 2884). So the state to compare with is `sim::setup` followed by one tick of the tree, and
// what the original does between those two calls and after the tree in that tick (the glue of the race tick handler) is the exclusion list below: each entry
// names the field, its writer outside the set-up and the tree, and why the simulation does not need it set. Everything not on the list must be equal.
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "setup_data_load.h"
#include "sim/bound_tree.h"
#include "sim/race_step.h"
#include "sim/setup.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "state_compare.h"
#include "tree_machine.h"

namespace kamata::v1 {

// A difference the set-up is not expected to remove: a field whose name starts with `field` (after the car's number), and why.
struct Exclusion {
  const char* field;
  const char* writer;
};

inline constexpr Exclusion kExclusions[] = {
    {"words frameWord", "the main loop's frame number (gp-0x5890), the host's: an Input of the step"},
    {"tint", "the car's colour values (+0x460): stored by the draw side each frame (0x21CA68); read by the particles only"},
    {"particlesAllowed", "+0xD7E: stored by 0x201540 in the tick handler after the tree; the tree clears it (0x204520) and 0x209658 reads it"},
    {"sound ", "the sound start (0x29A4B8, 0x2A13A0, 0x2A1118: ledger skip, Kamata's sound is its own design) and the sound code of the tick handler"},
    {"race playbackCount", "counted up every tick of the demo race by a call of the demo handler (0x2191F8) that is not ported (K5)"},
    {"race padPointers", "the pad source (0x2160A0) in the tick handler points them at the live pad words; the pad words are the host's Input"},
};

inline const Exclusion* excluded(const std::string& where) {
  std::string field = where;
  if (field.rfind("car ", 0) == 0) field = field.substr(field.find(' ', 4) + 1);
  for (const Exclusion& e : kExclusions)
    if (field.rfind(e.field, 0) == 0) return &e;
  return nullptr;
}

inline constexpr int kTicksBeforeEntry = 1;  // setup-and-seed.md 12.6

// Do the excluded fields reach the simulation? Two runs from the checked state, `kInfluenceTicks` ticks each: one as it is, one with the excluded fields taken
// from the recording (the sound; then also the colours and the permission to throw particles, which draw from the first random stream). The
// parts the simulation keeps (the race, the words, the cars) must stay equal for the first pair; the second pair says what the step's Input has to carry.
inline constexpr int kInfluenceTicks = 60;

inline void tickMany(sim::SimState& state, const sim::SimData& data) {
  sim::Events events;
  sim::BoundTree tree(state, data, events);
  for (int k = 0; k < kInfluenceTicks; ++k) tree.tick();
}

inline bool sameSimulation(const sim::SimState& a, const sim::SimState& b) {
  return std::memcmp(&a.race, &b.race, sizeof a.race) == 0 && std::memcmp(&a.words, &b.words, sizeof a.words) == 0 && std::memcmp(a.cars.data(), b.cars.data(), sizeof a.cars) == 0;
}

inline int checkInfluence(const sim::SimData& data, const sim::SimState& start, const sim::SimState& expected) {
  using namespace sim;
  auto plain = std::make_unique<SimState>(start);
  auto soundOnly = std::make_unique<SimState>(start);
  auto everything = std::make_unique<SimState>(start);
  soundOnly->sound = everything->sound = expected.sound;
  soundOnly->facts = everything->facts = expected.facts;
  for (std::size_t i = 0; i < everything->cars.size(); ++i) {
    everything->cars[i].particlesAllowed = expected.cars[i].particlesAllowed;
    for (std::size_t k = 0; k < 3; ++k) everything->cars[i].tint[k] = expected.cars[i].tint[k];
  }
  try {
    tickMany(*plain, data);
    tickMany(*soundOnly, data);
    tickMany(*everything, data);
  } catch (const SimFault& fault) {
    std::printf("  influence: a function refused: %s\n", fault.what());
    return 1;
  }
  const bool soundSame = sameSimulation(*plain, *soundOnly), allSame = sameSimulation(*plain, *everything);
  std::printf("  influence over %d ticks: the sound from the recording changes the simulation: %s; with the colours and particle permission too: %s\n", kInfluenceTicks,
              soundSame ? "no" : "YES", allSame ? "no" : "yes");
  return soundSame ? 0 : 1;
}

// Runs the set-up and the ticks and compares. Returns the number of fields that differ and are not excluded.
inline int checkWholeSetup(TreeMachine& machine, const sim::SimState& expected) {
  using namespace sim;
  std::vector<std::string> errors;
  auto data = loadData({machine.mutableRam(), machine.mutableScratchpad()}, errors);
  if (!data || !errors.empty()) {
    std::printf("  set-up: the data does not load: %s\n", errors.empty() ? "no data" : errors.front().c_str());
    return 1;
  }
  RaceConfig config;
  machine.withCall([&](Call& call) {
    loadTables(call, *data);
    loadSetupData(call, *data);
    config = loadRaceConfig(call);
  });
  config.libraryRandom = expected.libraryRandom;
  const auto seed = static_cast<std::uint16_t>(expected.words.savedSeed);
  auto state = std::make_unique<SimState>();
  try {
    Events setUpEvents;   // the set-up's sound requests: this check compares the state, not the driver's calls
    setup(*state, *data, config, seed, setUpEvents);
    Events events;
    BoundTree tree(*state, *data, events);
    for (int k = 0; k < kTicksBeforeEntry; ++k) {
      tree.tick();
      stepRaceAfterTree(*state, *data, events);  // the rules and the flow of the tick (0x215578 or 0x215668, 0x2161F8, 0x212118)
    }
  } catch (const SimFault& fault) {
    std::printf("  set-up: a function of the tree refused: %s\n", fault.what());
    return 1;
  }
  std::map<const Exclusion*, std::size_t> excludedCount;
  std::vector<std::string> residual;
  for (const FieldDifference& d : compareStates(*state, expected)) {
    if (const Exclusion* e = excluded(d.where)) ++excludedCount[e];
    else residual.push_back(d.where);
  }
  std::printf("  set-up (sim::setup, then %d tick%s): %zu fields differ that are not on the exclusion list\n", kTicksBeforeEntry, kTicksBeforeEntry == 1 ? "" : "s", residual.size());
  for (std::size_t i = 0; i < residual.size() && i < 40; ++i) std::printf("    %s\n", residual[i].c_str());
  for (const auto& [e, n] : excludedCount) std::printf("  excluded %zu x %s (%s)\n", n, e->field, e->writer);
  return (residual.empty() ? 0 : 1) + checkInfluence(*data, *state, expected);
}

}  // namespace kamata::v1
