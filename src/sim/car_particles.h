#pragma once
// The particles of one car (0x209140 from a wheel, 0x2093A8 from a spot of the body, 0x209568 the body's burst for the car's class): the sink the stages that
// end in a particle take (dump_timer_stage.h, excursion_stage.h, pulse_target_stage.h, wheel_particle_stage.h). Each particle is made by the kernels of
// particle.h from the car, the game's tables (particle_tables.h) and the random stream the stage passes (by reference: it is the state's first stream); it
// is written into the slot of its ring in the pool (particle_pool.h), field by field as the original does, and the ring's cursor moves on. Nothing else is written.
#include <cstddef>
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/particle.h"
#include "sim/particle_pool.h"
#include "sim/particle_tables.h"
#include "sim/random.h"

namespace kamata::sim {

class CarParticles {
 public:
  CarParticles(const Car& car, const CarBody& body, std::uint32_t carRef, std::uint32_t frameWord, const ParticleTables& tables, ParticlePool& pool)
      : car_(car), body_(body), ref_(carRef), frameWord_(frameWord), tables_(tables), pool_(pool) {}

  // 0x209140.
  void spawnWheelParticle(int wheel, bool burst, RandomStream& random) {
    const Wheel& w = car_.wheels[static_cast<std::size_t>(wheel)];
    WheelParticleInputs in{};
    in.frameWord = frameWord_;
    in.wheel = wheel;
    in.burst = burst;
    in.contact = w.contact != 0;
    in.anchor = w.anchor;
    in.lift = body_.wheels[static_cast<std::size_t>(wheel)].lift;
    in.axis = car_.localVelocity;
    in.scatter = tables_.wheelScatter;
    in.tint = tintOfCar();
    in.random = random;
    in.slots = pool_.cursors;
    const ParticleSpawn out = sim::spawnWheelParticle(in);
    if (!out.spawned) return;
    storeParticle(particleSlot(pool_, out.ring, out.slot), out.particle, ref_);
    pool_.cursors = out.slots;
    random = out.random;
  }

  // 0x209568: the body's burst for the car's class.
  void throwBodyBurst(RandomStream& random) {
    const ParticleClassRow& row = tables_.classes.at(body_.carClass);
    const BodyBurst burst = bodyBurst(row.selectors);
    for (std::int32_t i = 0; i < burst.count; ++i) spawnBodyParticle(burst.selectors[static_cast<std::size_t>(i)], random);
  }

 private:
  // 0x2093A8.
  void spawnBodyParticle(std::int32_t selector, RandomStream& random) {
    const std::int32_t magnitude = selector < 0 ? -selector : selector;
    BodyParticleInputs in{};
    in.selector = selector;
    in.spot = tables_.spots.at(static_cast<std::size_t>(magnitude - 1));
    in.sizeScale = tables_.bodySizeScale;
    in.depthScale = tables_.bodyDepthScale;
    in.tint = tintOfCar();
    in.random = random;
    in.smallSlot = pool_.cursors.smallRing;
    const BodyParticleSpawn out = sim::spawnBodyParticle(in);
    storeParticle(particleSlot(pool_, ParticleRing::Small, out.slot), out.particle, ref_);
    pool_.cursors.smallRing = out.smallSlot;
    random = out.random;
  }

  [[nodiscard]] ParticleTint tintOfCar() const {
    ParticleTint tint{};
    tint.byKind = tables_.tints;
    tint.car = carTintRow(car_.tint);
    return tint;
  }

  const Car& car_;
  const CarBody& body_;
  std::uint32_t ref_;
  std::uint32_t frameWord_;
  const ParticleTables& tables_;
  ParticlePool& pool_;
};

}  // namespace kamata::sim
