#pragma once
// The ageing of the particles (K3b B2b, register D32): 0x2090B8, which the frame handlers (0x212748, 0x2191F8, 0x216620) call once a tick before the update tree,
// walks the pool and calls 0x208BE0 for each particle that has time left. A particle moves by its velocity; its phase says what else happens:
//   0  near the car (wheel smoke): pushed by the car's own velocity; when it leaves the box of the car's footprint it is flung out (four draws of the game's
//      first random stream) and goes to phase 1
//   1  free of the car but still in its frame: the same test with half a unit more room, or below a floor height, hands it to the world: phase 3, one draw,
//      and its position and velocity (plus the car's velocity) are moved from the car's frame to the world by the car's matrix
//   2  body dust (kind 2): no transitions
//   3  in the world: the velocity is damped
// The alpha is a part of the time left; the texture offsets advance by the spin; the size grows by the alpha. Roles are assumed from the arithmetic; the names
// are fields-particle.md's. Plain float, the game's order; the lanes of the vectors are all four (the w lane of a position drifts for a body particle, whose
// velocity has w = 1: the original's vector unit adds and scales every lane, and phase 3 transforms by the matrix's fourth row too).
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/particle.h"
#include "sim/particle_pool.h"
#include "sim/particle_tables.h"
#include "sim/random.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The car a particle belongs to: its velocity and matrix and tint (state), the corners of its footprint (its body).
struct ParticleOwner {
  const Car& car;
  const CarBody& body;
};

namespace particle_ageing_detail {

// The alpha byte: the part of `over` that is left, times `scale`, as an unsigned integer's low byte (0x2D2CD0 and `sb`). A particle is aged only with time left (`remaining` above
// zero), so a zero divisor gives +Inf in plain float and the game's largest float times 88 overflows to the same: the conversion saturates to 0xFF either way, no guard is needed
// (V0 fuzzes zero divisors and equals the generated function).
inline std::uint8_t alphaOf(float remaining, float over, float scale) {
  return static_cast<std::uint8_t>(core::truncateToUint32((remaining / over) * scale));
}

// `c.lt.s limit, |coordinate|` as the original writes it: negate a negative coordinate, then compare.
inline bool beyond(float limit, float coordinate) { return coordinate < 0.0f ? limit < -coordinate : limit < coordinate; }

// The four texture offsets advance by their spin times the alpha (plus 0x40), a 256th of it (rounded toward zero), and stay in [-0x1FF, 0x1FF] by the C remainder.
inline void advanceTexture(ParticleRecord& p) {
  for (std::size_t i = 0; i < p.spin.size(); ++i) {
    const std::int32_t product = core::multiplyWrapped(p.spin[i], static_cast<std::int32_t>(p.alpha) + 0x40);
    const std::int32_t step = (product > -1 ? product : product + 0xFF) >> 8;
    const std::int32_t moved = static_cast<std::int16_t>(static_cast<std::uint16_t>(static_cast<std::uint32_t>(p.texture[i]) + static_cast<std::uint32_t>(step)));
    const std::int32_t shifted = moved + 0x200;
    const std::int32_t whole = ((shifted > -1 ? shifted : moved + 0x3FF) >> 9) * 512;
    p.texture[i] = static_cast<std::int16_t>(shifted - whole);
  }
}

inline void setColour(ParticleRecord& p, const std::array<TintRow, 4>& tints, const Car& car) {
  if (p.kind < 0 || static_cast<std::size_t>(p.kind) >= tints.size()) throw SimFault("the particle ageing: a kind outside the tint table");
  const TintRow carTint = carTintRow(car.tint);
  p.colour = particleColour(tints[static_cast<std::size_t>(p.kind)], carTint);
}

}  // namespace particle_ageing_detail

// 0x208BE0: one particle's tick, after the time step has been taken off its time left.
inline void ageParticle(ParticleRecord& p, const ParticleOwner& owner, const std::array<TintRow, 4>& tints, const ParticleAgeingConstants& c, float timeStep, RandomStream& random) {
  using namespace particle_ageing_detail;
  advanceTexture(p);
  const float boxX = owner.body.footprint[1].x, boxZ = owner.body.footprint[1].z;
  switch (p.phase) {
    case 0: {
      setColour(p, tints, owner.car);
      p.velocity = core::add(p.velocity, core::scale(owner.car.localVelocity, c.pushScale));
      p.alpha = 0x30;
      p.atRelease = p.remaining;
      if (beyond(boxX, p.position.x) || beyond(boxZ, p.position.z)) {
        p.phase = 1;
        p.velocity = core::scale(p.velocity, c.speedBase - random.fraction() * 0.25f);
        p.velocity.y = p.velocity.y - random.fraction() * 3.0f;
        p.velocity.x = p.velocity.x + (random.fraction() - 0.5f) * 4.0f;
        p.velocity.z = p.velocity.z + (random.fraction() - 0.5f) * 4.0f;
      }
      break;
    }
    case 1: {
      setColour(p, tints, owner.car);
      p.alpha = alphaOf(p.remaining, p.atRelease, 88.0f);
      if (beyond(boxX + 0.5f, p.position.x) || beyond(boxZ + 0.5f, p.position.z) || p.position.y < c.floorHeight) {
        p.phase = 3;
        p.velocity.y = random.fraction() * -2.0f;
        p.position = core::transform(owner.car.carMatrix, p.position);
        p.velocity = core::add(p.velocity, owner.car.localVelocity);
        p.velocity = core::transform(owner.car.carMatrix, p.velocity);
        p.atRelease = p.remaining;
        p.alpha = alphaOf(p.remaining, p.remaining, 88.0f);
      }
      break;
    }
    case 2:
      p.alpha = alphaOf(p.remaining, p.duration, 64.0f);
      break;
    case 3:
      p.velocity = core::scale(p.velocity, c.damping);
      p.alpha = alphaOf(p.remaining, p.atRelease, 88.0f);
      break;
    default:
      break;  // a phase the game never writes: only the common part
  }
  p.position = core::add(p.position, core::scale(p.velocity, timeStep));
  if (p.kind == 2) {
    p.alpha = static_cast<std::uint8_t>(p.alpha * 3u);
    p.size = p.size + timeStep * 240.0f;
    return;
  }
  p.size = p.size + ((static_cast<float>(p.alpha) * 250.0f) / 88.0f) * timeStep;
  if (p.kind == 3) p.alpha = static_cast<std::uint8_t>(p.alpha >> 2);
  else if (p.alpha < 12) p.remaining = 0.0f;
}

// 0x2090B8: every particle with time left, the small ring first and then the large (the order of the draws of `random`). The time step comes off the time left, which
// stops at zero, and a particle whose time has run out is dead from that tick on: it is not aged (the original skips the call of 0x208BE0 on the tick the time reaches
// zero). `ownerOf(ref)` is the owner's `ParticleOwner` (and refuses a ref that names no car).
template <class OwnerOf>
void stepParticleAgeing(ParticlePool& pool, OwnerOf&& ownerOf, const std::array<TintRow, 4>& tints, const ParticleAgeingConstants& constants, float timeStep, RandomStream& random) {
  forEachParticle(pool, [&](ParticleRecord& p) {
    if (!(0.0f < p.remaining)) return;
    const float left = p.remaining - timeStep;
    if (left <= 0.0f) {
      p.remaining = 0.0f;
      return;
    }
    p.remaining = left;
    ageParticle(p, ownerOf(p.owner), tints, constants, timeStep, random);
  });
}

}  // namespace kamata::sim
