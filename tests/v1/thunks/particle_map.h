#pragma once
// The field map of a record of the particle pool (sim/particle_pool.h) in the original's block: 0x200 records of 0x50 bytes from 0x335260 (the small ring) and 0x180
// from 0x33F260 (the large), the two ring cursors at 0x346A60 and 0x346A64. The table is docs/behaviour/fields-particle.md. The word at +0x4C is not mapped: no code
// of the frame writes or reads it (census of the generated listings, K3b B2b). The owner is a ref (the car's index plus one) in the state and a pointer in the image.
#include <array>
#include <cstring>

#include "field_map.h"
#include "sim/particle_pool.h"

namespace kamata::v1 {

namespace particle_pool {
inline constexpr std::uint32_t kSmallRing = 0x335260, kLargeRing = 0x33F260, kRecordBytes = 0x50, kCursors = 0x346A60;
inline constexpr std::uint32_t kSmallCount = sim::kSmallRingSize, kLargeCount = sim::kLargeRingSize;
}  // namespace particle_pool

inline constexpr auto kParticleMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::ParticleRecord, position, 0x00, State),
    KAMATA_FIELD(sim::ParticleRecord, velocity, 0x10, State),
    KAMATA_FIELD(sim::ParticleRecord, remaining, 0x20, State),
    KAMATA_FIELD(sim::ParticleRecord, duration, 0x24, State),
    KAMATA_FIELD(sim::ParticleRecord, atRelease, 0x28, State),
    KAMATA_FIELD(sim::ParticleRecord, colour, 0x2C, Output),
    KAMATA_FIELD(sim::ParticleRecord, alpha, 0x2F, State),
    KAMATA_FIELD(sim::ParticleRecord, phase, 0x30, State),
    KAMATA_FIELD(sim::ParticleRecord, kind, 0x32, State),
    KAMATA_FIELD(sim::ParticleRecord, size, 0x34, State),
    KAMATA_FIELD(sim::ParticleRecord, spin, 0x38, State),
    KAMATA_FIELD(sim::ParticleRecord, texture, 0x40, State),
    KAMATA_REF(sim::ParticleRecord, owner, 0x48, State),
});
static_assert(validMap<particle_pool::kRecordBytes>(kParticleMap, sizeof(sim::ParticleRecord), alignof(sim::ParticleRecord)));

// The fields that differ between two pools, each as `visit(ring, index, field, bytes of a, bytes of b, byte count)`: the first divergence of a lockstep, by name.
template <class Visit>
void walkParticleDifferences(const sim::ParticlePool& a, const sim::ParticlePool& b, Visit&& visit) {
  const auto records = [&](const char* ring, const auto& x, const auto& y) {
    for (std::size_t i = 0; i < x.size(); ++i) {
      const auto* p = reinterpret_cast<const std::uint8_t*>(&x[i]);
      const auto* q = reinterpret_cast<const std::uint8_t*>(&y[i]);
      for (const FieldEntry& f : kParticleMap)
        if (std::memcmp(p + f.memberOffset, q + f.memberOffset, f.bytes) != 0) visit(ring, i, f.name, p + f.memberOffset, q + f.memberOffset, static_cast<std::size_t>(f.bytes));
    }
  };
  records("small", a.small, b.small);
  records("large", a.large, b.large);
  if (std::memcmp(&a.cursors, &b.cursors, sizeof a.cursors) != 0)
    visit("cursors", 0, "cursors", reinterpret_cast<const std::uint8_t*>(&a.cursors), reinterpret_cast<const std::uint8_t*>(&b.cursors), sizeof a.cursors);
}

}  // namespace kamata::v1
