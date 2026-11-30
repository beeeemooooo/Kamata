// The aggregate of the update tree's state (src/sim/sim_state.h, docs/behaviour/simstate.md 1.2): a copy is the same bytes, a changed word is
// seen by the comparison and the hash, and the pool is the game's.
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include "check.h"
#include "sim/sim_state.h"

int g_failures = 0;

namespace {

using kamata::sim::SimState;

std::unique_ptr<SimState> zeroState() {
  auto state = std::make_unique<SimState>();
  std::memset(state.get(), 0, sizeof(SimState));
  return state;
}

// A state with a value in every kind of record the aggregate holds.
std::unique_ptr<SimState> filledState() {
  auto state = zeroState();
  state->race.carCount = 14;
  state->race.allCars[13] = 13;
  state->words.randomFirst = 0x12345678u;
  state->cars[static_cast<std::size_t>(kamata::sim::kMaxRaceCars) - 1].randomState = 0xCAFEu;
  state->sound.voices[47].key = 2;
  state->sound.globals.soundId = 0x1F40;
  state->libraryRandom = 1u;
  state->facts.trailLevels[1][3].levels[0][5] = 9;
  return state;
}

void aCopyIsTheSameBytes() {
  const auto a = filledState();
  auto b = zeroState();
  CHECK(!kamata::sim::sameBytes(*a, *b));
  *b = *a;
  CHECK(kamata::sim::sameBytes(*a, *b));
  CHECK(kamata::sim::stateHash(*a) == kamata::sim::stateHash(*b));
  CHECK(kamata::sim::stateHash(*a) != kamata::sim::stateHash(*zeroState()));
  CHECK(kamata::sim::stateHash(*zeroState()) == kamata::sim::stateHash(*zeroState()));
}

// The comparison and the hash see a change in each part of the aggregate, the last byte of a record included.
void aChangeInAnyPartIsSeen() {
  const auto a = filledState();
  const auto probe = [&](auto change) {
    auto b = zeroState();
    *b = *a;
    change(*b);
    CHECK(!kamata::sim::sameBytes(*a, *b));
    CHECK(kamata::sim::stateHash(*a) != kamata::sim::stateHash(*b));
  };
  probe([](SimState& s) { s.race.throttlePressed[1] ^= 1; });
  probe([](SimState& s) { s.words.trailCounter += 1; });
  probe([](SimState& s) { s.cars[0].randomState ^= 1; });
  probe([](SimState& s) { s.sound.requestSlots[7].next ^= 1; });
  probe([](SimState& s) { s.facts.trailLevels[0][0].finished[0] ^= 1; });
  probe([](SimState& s) { s.libraryRandom ^= 1; });
}

// The tail padding of the generated records (the car has two bytes) is zero in a value-initialised state, whatever the storage held before.
void aStateBuiltByValueInitialisationHasZeroPadding() {
  alignas(SimState) static unsigned char storage[sizeof(SimState)];
  std::memset(storage, 0xFF, sizeof(storage));
  const SimState* built = new (storage) SimState{};
  CHECK(kamata::sim::sameBytes(*built, *zeroState()));
}

// The pool is the game's 14 cars and the hub's list of them has one place for each.
static_assert(static_cast<std::size_t>(kamata::sim::kMaxRaceCars) == 14);
static_assert(sizeof(kamata::sim::Race::allCars) / sizeof(std::uint32_t) == static_cast<std::size_t>(kamata::sim::kMaxRaceCars));

}  // namespace

int main() {
  aCopyIsTheSameBytes();
  aChangeInAnyPartIsSeen();
  aStateBuiltByValueInitialisationHasZeroPadding();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("sim state tests passed (SimState %zu bytes: race %zu, words %zu, cars %zu, sound %zu, facts %zu)\n", sizeof(SimState),
              sizeof(kamata::sim::Race), sizeof(kamata::sim::GlobalWords), sizeof(kamata::sim::Car) * static_cast<std::size_t>(kamata::sim::kMaxRaceCars),
              sizeof(kamata::sim::SoundState), sizeof(kamata::sim::Facts));
  return 0;
}
