#pragma once
// The pool of the particles (K3b B2b, register D32): the game's 0x380 records of 0x50 bytes, a small ring of 0x200 and a large ring of 0x180, as `SimState` holds
// them. The spawns (particle.h, car_particles.h) write a record and move the ring's cursor; the ageing (particle_ageing.h) walks every record once a tick, before the
// update tree, and draws the game's first random stream, which is why the pool is state and not presentation (docs/status/k3b-effects.md 1.1). The names are what
// the ageing shows the words to be (docs/behaviour/fields-particle.md); a record the ageing does not touch since its spawn keeps the words the spawn did not write
// (the alpha, the texture steps and the time at release stay as the slot's last particle left them, and the next particle's first ageing reads the alpha).
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "core/vec4.h"
#include "sim/particle.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

struct ParticleRecord {
  core::Vec4 position;                 // +0x00; local to the owner car while `phase` is below 3, in the world after
  core::Vec4 velocity;                 // +0x10
  float remaining;                     // +0x20; seconds left: 0x2090B8 takes the tick off, a record with none left is dead
  float duration;                      // +0x24; seconds it started with (the alpha of phase 2 is the part left of it)
  float atRelease;                     // +0x28; `remaining` when the particle left the owner's box (phase 0 to 1) or was made world-space (1 to 3)
  std::array<std::uint8_t, 3> colour;  // +0x2C; the tint table's row for the kind times the owner's tint (0x208B80)
  std::uint8_t alpha;                  // +0x2F
  std::int16_t phase;                  // +0x30; 0 and 1 wheel smoke near the car, 2 body dust, 3 free in the world
  std::int16_t kind;                   // +0x32; the row of the tint table; 2 and 3 age differently
  float size;                          // +0x34; the sprite's size, grown every tick by the alpha
  std::array<std::int16_t, 4> spin;    // +0x38; the texture steps per tick
  std::array<std::int16_t, 4> texture; // +0x40; the texture offsets the steps add to, kept below 0x200
  std::uint32_t owner;                 // +0x48; the car's ref (index plus one), 0 for none
};
static_assert(sizeof(ParticleRecord) == 0x4C && std::is_trivially_copyable_v<ParticleRecord> && std::is_standard_layout_v<ParticleRecord>);

inline constexpr std::size_t kParticleCount = static_cast<std::size_t>(kSmallRingSize) + static_cast<std::size_t>(kLargeRingSize);

struct ParticlePool {
  std::array<ParticleRecord, static_cast<std::size_t>(kSmallRingSize)> small;  // 0x335260 up; the ageing walks it first
  std::array<ParticleRecord, static_cast<std::size_t>(kLargeRingSize)> large;  // 0x33F260 up
  RingSlots cursors;                                                           // the next free slot of each ring (0x346A60, 0x346A64)
};
static_assert(sizeof(ParticlePool) == sizeof(ParticlePool::small) + sizeof(ParticlePool::large) + sizeof(RingSlots), "the pool has no padding");

// The record a spawn writes, which the original's slot cursor names. A cursor outside its ring is a defect of the state: the original would write outside the pool.
inline ParticleRecord& particleSlot(ParticlePool& pool, ParticleRing ring, std::int32_t slot) {
  const bool small = ring == ParticleRing::Small;
  const std::int32_t size = small ? kSmallRingSize : kLargeRingSize;
  if (slot < 0 || slot >= size) throw SimFault("the particle pool: a ring cursor outside its ring");
  return small ? pool.small[static_cast<std::size_t>(slot)] : pool.large[static_cast<std::size_t>(slot)];
}

// A spawn's words into the slot (0x209140, 0x2093A8): the words the original writes and no others.
inline void storeParticle(ParticleRecord& record, const Particle& p, std::uint32_t owner) {
  record.position = p.position;
  record.velocity = p.velocity;
  record.remaining = p.remaining;
  record.duration = p.duration;
  record.colour = p.colour;
  record.phase = p.phase;
  record.kind = p.kind;
  record.size = p.size;
  record.spin = p.spin;
  record.owner = owner;
}

// Every record in the order the ageing walks them.
template <class Visit>
void forEachParticle(ParticlePool& pool, Visit&& visit) {
  for (ParticleRecord& record : pool.small) visit(record);
  for (ParticleRecord& record : pool.large) visit(record);
}

}  // namespace kamata::sim
