#pragma once
// The game's tables and floats the particles read (rodata and the data section): the tint of each kind of particle, the spots of the body a burst throws
// from, the class rows (the spots a class's burst uses and the class's number for the dump timer) and the constants of the spawns. `SimData` holds them
// (game_constants.h); `CarParticles` (car_particles.h) reads them.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/vec4.h"
#include "sim/particle.h"

namespace kamata::sim {

// The spots of the body are the 18 vectors of the game's table (from 0x2E2370 to the class rows at 0x2E2490); the class rows are indexed by the car's class,
// the cars' classes go up to 17 (Pac-Man's cars, K6 M1): the table holds 16 rows (0x2E2490 to 0x2E25D0) and the memory after it is zero up to 0x2E2600, so the rows 16 and 17 are zero rows [observed: the loader reads them from the executable, `v1_load_k6`].
inline constexpr std::size_t kParticleSpots = 18, kParticleClasses = 18;

struct ParticleClassRow {
  std::array<std::int32_t, 4> selectors;  // the spots the class's burst throws from
  float dumpValue;                        // the class's number for the dump timer (0x209658)
};

// The four words of the data section the ageing reads (gp - 0x7B80 to gp - 0x7B74; particle_ageing.h).
struct ParticleAgeingConstants {
  float pushScale = 0;    // phase 0: how much of the car's velocity a particle near it picks up
  float speedBase = 0;    // phase 0 to 1: the velocity's scale, less a quarter of a draw
  float floorHeight = 0;  // phase 1: a particle below this height is the world's
  float damping = 0;      // phase 3: the velocity's scale every tick
};

struct ParticleTables {
  std::array<TintRow, 4> tints{};                 // a row for each kind of particle
  std::array<core::Vec4, kParticleSpots> spots{};
  std::array<ParticleClassRow, kParticleClasses> classes{};
  float wheelScatter = 0;                         // 0x209140: the sideways scatter
  float bodySizeScale = 0, bodyDepthScale = 0;    // 0x2093A8
  ParticleAgeingConstants ageing{};               // 0x208BE0
};

}  // namespace kamata::sim
