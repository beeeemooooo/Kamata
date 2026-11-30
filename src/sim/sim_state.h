#pragma once
// SimState (docs/behaviour/simstate.md 1 and 2): everything the update tree writes and reads back, as records of plain values in one aggregate.
// `sim::step` takes it by reference. `sameBytes` and `stateHash` (a replay's per-tick hash) are for Kamata against Kamata: two runs, two compilers.
// A comparison with the oracle goes by field and class through the maps (simstate.md 8.2).
// Where each member sits in the game's memory is the field maps of tests/v1/thunks; `src` knows none of it (simstate.md 1.4).
//
// Not in it, on purpose: the tables the tree only reads (the course, the car specifications, the table of sounds, the constants of the data section:
// `SimData`, simstate.md 3).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "core/hash.h"
#include "sim/car_record.h"
#include "sim/global_words_record.h"
#include "sim/intro_clock.h"
#include "sim/pad_record.h"
#include "sim/particle_pool.h"
#include "sim/trail_fade.h"
#include "sim/player_second_record.h"
#include "sim/player_sound_record.h"
#include "sim/player_status_record.h"
#include "sim/race.h"
#include "sim/race_end.h"
#include "sim/race_record.h"
#include "sim/sound_state.h"

namespace kamata::sim {

// What is written and never read back by the tree: the renderer and the sound read it. Cut away as a unit if a view adapter replaces it
// (simstate.md 2). The classes `Output` of the other records move here with `SimData` and `Facts` (ARCHITECTURE.md, debt row on classes).
struct Facts {
  std::array<std::array<TrailLevels, kTrailSlots>, kTrailViews> trailLevels;  // 0x229168: the light trails' levels, which the fade steps and the draw (0x229290) writes (docs/behaviour/render-trails.md 1.2)
};

// The tables of the players' records the game keeps: the human players first, then the computer-driven cars (one record each, 16 in all).
inline constexpr std::size_t kPlayerTable = 16;
inline constexpr std::size_t kFirstComputerRecord = 2;  // the table holds the two human players first

struct SimState {
  Race race;                    // the hub and the world record of the game
  GlobalWords words;            // the words of the data section the tree writes (the streams, the pad words)
  std::array<Car, kMaxRaceCars> cars;   // the game's pool: car i is pool index i; the hub's lists name it (simstate.md 3.4)
  std::array<PlayerStatus, kPlayerTable> status;           // 0x2289F8, 0x205E90, 0x203DF0
  std::array<PlayerSoundRecord, kPlayerTable> playerSounds;  // 0x216CC8, 0x216920, 0x217420
  std::array<PlayerSecondRecord, kPlayerSecondRecords> playerSeconds;  // 0x203BD0, 0x216CC8
  std::array<Pad, kPadCount> pads;  // 0x211778's callees (the vibration), 0x204018; the buttons and the sticks are `External`: the host's
  SoundState sound;
  std::uint32_t libraryRandom;  // the state of the C library's `rand` (ours: the game keeps it in a heap record the loader finds, simstate.md 6.3)
  ParticlePool particles;       // 0x335260: the smoke and dust of the cars and the ring cursors; the spawns write it and 0x2090B8 ages it (D32, simstate.md 8.3)
  Facts facts;
  RaceEnd end;                  // 0x1DDF590: the word the race is ended with (race_end.h)
  std::uint32_t raceLeft;       // ours: 1 once the leave (0x212C70) has run; the original's is the flow's handler word, which takes the exit word then (race_outcome.h)
  IntroClock intro;             // 0x1D691B0, 0x1D691B4: the race-start flyover's counter and the state of its end (intro_clock.h; the game steps them in the view driver, Kamata in the simulation tick, D464)
};

// Plain values, nothing of its own: copied with `=`, compared and hashed by its bytes (simstate.md 1.2). No member has padding: the generated records name their tail
// bytes (`tailPadding`) and their size is asserted to be their members', and the sums below cover the aggregates. A copy, `sameBytes` and `stateHash`
// therefore see members only; a state in indeterminate storage is not a state (tests/sim_state_test.cpp, `aStateBuiltByValueInitialisationHasZeroPadding`).
namespace detail {
template <class T>
inline constexpr bool kPlainRecord = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> && sizeof(T) % 4 == 0;
}  // namespace detail
static_assert(detail::kPlainRecord<Race> && detail::kPlainRecord<GlobalWords> && detail::kPlainRecord<Car> && detail::kPlainRecord<PlayerStatus> && detail::kPlainRecord<PlayerSoundRecord> && detail::kPlainRecord<PlayerSecondRecord> && detail::kPlainRecord<Pad> &&
              detail::kPlainRecord<SoundState> && detail::kPlainRecord<SoundVoice> && detail::kPlainRecord<SoundGroup> && detail::kPlainRecord<ParticlePool> && detail::kPlainRecord<Facts> && detail::kPlainRecord<IntroClock> && detail::kPlainRecord<RaceEnd> && detail::kPlainRecord<SimState>);
static_assert(sizeof(SoundState) == sizeof(SoundState::voices) + sizeof(SoundState::voiceStates) + sizeof(SoundState::ramps) +
                                        sizeof(SoundState::requestSlots) + sizeof(SoundState::globals) + sizeof(SoundState::reverbs) + sizeof(SoundState::common) + sizeof(SoundState::handles) + sizeof(SoundState::streams) + sizeof(SoundState::engineVoices) + sizeof(SoundState::carEffects) + sizeof(SoundState::carSound) + sizeof(SoundState::carRecords) + sizeof(SoundState::listeners) + sizeof(SoundState::carHandles) + sizeof(SoundState::startCountdown) +
                                        sizeof(SoundState::course) + sizeof(SoundState::groups),
              "the sound part has no padding between its members");
static_assert(sizeof(Facts) == sizeof(Facts::trailLevels), "the facts have no padding");
static_assert(sizeof(SimState) == sizeof(Race) + sizeof(GlobalWords) + sizeof(SimState::cars) + sizeof(SimState::status) + sizeof(SimState::playerSounds) + sizeof(SimState::playerSeconds) + sizeof(SimState::pads) + sizeof(SoundState) +
                                      sizeof(std::uint32_t) + sizeof(ParticlePool) + sizeof(Facts) + sizeof(RaceEnd) + sizeof(std::uint32_t) + sizeof(IntroClock),
              "the aggregate has no padding between its members");

inline bool sameBytes(const SimState& a, const SimState& b) { return std::memcmp(&a, &b, sizeof(SimState)) == 0; }

inline std::uint64_t stateHash(const SimState& state) { return core::fnv1a64(&state, sizeof(SimState)); }

}  // namespace kamata::sim
