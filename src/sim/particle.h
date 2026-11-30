#pragma once
// The particles a car throws off (0x209140 from a wheel, 0x2093A8 from the body) and the burst that asks for them (0x209568). A
// particle is a record in one of two rings of the game's data; a spawn picks the next slot of its ring, fills the
// record from the car and from the game's random numbers, and moves the ring on. The roles are assumed from the arithmetic (smoke
// from a spinning wheel, dust or sparks from the body); the fields have the names of what they hold. Pure functions of values: the
// owner pointer of a record, the ring addresses and where each input lives are in the thunks and docs/behaviour/fields-particle.md.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "sim/random.h"

namespace kamata::sim {

inline constexpr std::int32_t kSmallRingSize = 0x200;
inline constexpr std::int32_t kLargeRingSize = 0x180;

enum class ParticleRing { Small, Large };

// The next free slot of each ring.
struct RingSlots {
  std::int32_t smallRing, largeRing;
};

// The slot after `slot` in a ring of `size` records: the remainder, which keeps a negative slot where it is, as the original's does.
inline std::int32_t nextSlot(std::int32_t slot, std::int32_t size) { return (slot + 1) % size; }

// What a spawn writes into a record of the pool (particle_pool.h has the whole record). The names are what the ageing (0x208BE0) shows the words to be: the
// time the particle has left (`remaining`, which 0x2090B8 takes the tick off) and the time it started with (`duration`), the sprite's size (`size`, which grows).
struct Particle {
  core::Vec4 position, velocity;
  float remaining, duration;
  std::array<std::uint8_t, 3> colour;
  std::int16_t phase;  // written 0 for a wheel particle and 2 for a body one
  std::int16_t kind;   // chooses the row of the tint table
  float size;
  std::array<std::int16_t, 4> spin;
};

using TintRow = std::array<std::int32_t, 3>;

struct ParticleTint {
  std::array<TintRow, 4> byKind;  // the game's table, a row per kind
  TintRow car;                    // the car's own three values
};

// 0x208B80: the colour of a particle, each byte the table's value times the car's, shifted down by 8.
// The car's three colour values as a row of the tint table's kind (0x208B80 reads them from the owner).
inline TintRow carTintRow(const std::uint32_t (&tint)[3]) { return {static_cast<std::int32_t>(tint[0]), static_cast<std::int32_t>(tint[1]), static_cast<std::int32_t>(tint[2])}; }

inline std::array<std::uint8_t, 3> particleColour(const TintRow& kindRow, const TintRow& car) {
  std::array<std::uint8_t, 3> colour{};
  for (std::size_t i = 0; i < colour.size(); ++i)
    colour[i] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(kindRow[i]) * static_cast<std::uint32_t>(car[i])) >> 8);
  return colour;
}

namespace particle_detail {
// The spin values: the low six bits of a draw, centred.
inline std::int16_t spinFrom(std::uint32_t draw) { return static_cast<std::int16_t>((draw & 0x3Fu) - 0x20u); }
inline std::array<std::int16_t, 4> drawSpin(RandomStream& random) {
  std::array<std::int16_t, 4> spin{};
  for (std::int16_t& value : spin) value = spinFrom(random.value());
  return spin;
}
}  // namespace particle_detail

struct WheelParticleInputs {
  std::uint32_t frameWord;   // the game's frame word: a wheel spawns only on the frames whose low bit is its own index's
  std::int32_t wheel;        // 2 or 3
  bool burst;                // the caller asks for the burst kind
  bool contact;              // the wheel's contact word is nonzero
  core::Vec4 anchor;         // the wheel's anchor in the world
  float lift;                // added to the anchor's y
  core::Vec4 axis;           // the car's axis; the particle leaves along its opposite
  float scatter;             // the game's constant for the sideways scatter
  ParticleTint tint;
  RandomStream random;
  RingSlots slots;
};

struct ParticleSpawn {
  bool spawned;  // false: nothing changed
  ParticleRing ring;
  std::int32_t slot;  // the slot written
  Particle particle;
  RandomStream random;
  RingSlots slots;
};

// 0x209140.
inline ParticleSpawn spawnWheelParticle(const WheelParticleInputs& in) {
  ParticleSpawn out{};
  out.random = in.random;
  out.slots = in.slots;
  if ((in.frameWord & 1u) != (static_cast<std::uint32_t>(in.wheel) & 1u)) return out;
  out.spawned = true;
  RandomStream& random = out.random;
  const float lifetime = [&] {
    const float draw = random.fraction();
    return (draw * draw + draw * draw) + 1.0f;
  }();
  if (lifetime < 2.0f) {
    out.ring = ParticleRing::Small;
    out.slot = in.slots.smallRing;
    out.slots.smallRing = nextSlot(in.slots.smallRing, kSmallRingSize);
  } else {
    out.ring = ParticleRing::Large;
    out.slot = in.slots.largeRing;
    out.slots.largeRing = nextSlot(in.slots.largeRing, kLargeRingSize);
  }
  Particle& p = out.particle;
  p.remaining = lifetime;
  p.duration = lifetime;
  p.position = in.anchor;
  p.position.y = p.position.y + in.lift;
  p.velocity = core::scale(core::normalize(in.axis), -1.0f);
  p.velocity.x = p.velocity.x + p.velocity.x * in.scatter * (random.fraction() - 0.5f);
  p.velocity.z = p.velocity.z + p.velocity.z * in.scatter * (random.fraction() - 0.5f);
  p.velocity.y = p.velocity.y - random.fraction();
  p.phase = 0;
  p.kind = in.burst ? 3 : (in.contact ? 1 : 0);
  p.colour = particleColour(in.tint.byKind[static_cast<std::size_t>(p.kind)], in.tint.car);
  p.spin = particle_detail::drawSpin(random);
  p.size = random.fraction() * 10.0f + 20.0f;
  return out;
}

struct BodyParticleInputs {
  std::int32_t selector;     // which spot of the body (1 and up), negative: mirrored
  core::Vec4 spot;           // the table's row for |selector|
  float sizeScale;           // the game's constant: the size is a draw times it plus it
  float depthScale;          // the game's constant: how far a draw moves the spot back
  ParticleTint tint;
  RandomStream random;
  std::int32_t smallSlot;
};

struct BodyParticleSpawn {
  std::int32_t slot;  // in the small ring
  Particle particle;
  RandomStream random;
  std::int32_t smallSlot;  // the ring moved on
};

// 0x2093A8.
inline BodyParticleSpawn spawnBodyParticle(const BodyParticleInputs& in) {
  BodyParticleSpawn out{};
  out.random = in.random;
  RandomStream& random = out.random;
  out.slot = in.smallSlot;
  out.smallSlot = nextSlot(in.smallSlot, kSmallRingSize);
  Particle& p = out.particle;
  const float lifetime = random.fraction() * in.sizeScale + in.sizeScale;
  p.remaining = lifetime;
  p.duration = lifetime;
  p.position = in.spot;
  if (in.selector < 0) p.position.x = -p.position.x;
  p.position.z = p.position.z - random.fraction() * in.depthScale;
  p.velocity = {0.0f, 0.0f, 0.0f, 1.0f};
  p.velocity.z = -4.0f - random.fraction() * 3.0f;
  p.velocity.x = p.velocity.x + (random.fraction() - 0.5f) * 0.5f;
  p.velocity.y = p.velocity.y + (random.fraction() - 0.5f) * 0.5f;
  p.phase = 2;
  p.kind = 2;
  p.colour = particleColour(in.tint.byKind[2], in.tint.car);
  p.spin = particle_detail::drawSpin(random);
  p.size = 8.0f;
  return out;
}

// 0x209568: the spots a class asks for, each of its four selectors that is not zero repeated for a burst of five.
inline constexpr std::int32_t kBodyBurst = 5;
struct BodyBurst {
  std::array<std::int32_t, 4 * kBodyBurst> selectors;
  std::int32_t count;
};
inline BodyBurst bodyBurst(const std::array<std::int32_t, 4>& classSelectors) {
  BodyBurst burst{};
  for (const std::int32_t selector : classSelectors)
    if (selector != 0)
      for (std::int32_t i = 0; i < kBodyBurst; ++i) burst.selectors[static_cast<std::size_t>(burst.count++)] = selector;
  return burst;
}

}  // namespace kamata::sim
