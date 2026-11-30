// The functions that end in a particle, a spark or the fade of the sound voices (docs/behaviour/simstate.md 9.5, 9.6).
#include <cstddef>

#include "core/library_random.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/cars_by_ref.h"
#include "sim/dump_timer_stage.h"
#include "sim/excursion_stage.h"
#include "sim/spark_trigger_stage.h"
#include "sim/status_slot.h"
#include "sim/trail_fade_stage.h"
#include "sim/wheel_particle_stage.h"

namespace kamata::sim {

void BoundTree::wheelParticles(std::uint32_t car) {
  Car& c = carAt(car);
  bound::withFirstRandom(state_, data_, car, c, [&](CarParticles& particles, RandomStream& random) {
    stepCarWheelParticles(c, bodyAt(car), random, data_.constants.wheelParticleFloors, particles);
  });
}

void BoundTree::dumpTimer(std::uint32_t car) {
  Car& c = carAt(car);
  bound::withFirstRandom(state_, data_, car, c, [&](CarParticles& particles, RandomStream& random) {
    stepCarDumpTimer(
        c, bodyAt(car), random, data_.constants.dumpTimer, world(),
        [this](std::int32_t carClass) { return bound::entry(data_.constants.particles.classes, static_cast<std::size_t>(carClass), "dumpTimer", "a class outside the table").dumpValue; },
        particles);
  });
}

void BoundTree::excursion(std::uint32_t car) {
  Car& c = carAt(car);
  const World now = world();
  bound::withFirstRandom(state_, data_, car, c, [&](CarParticles& particles, RandomStream& random) {
    stepCarExcursion(c, random, data_.constants.excursion, now, particles);
  });
}

void BoundTree::sparkTrigger(std::uint32_t car) {
  stepCarSparkTrigger(carAt(car), state_.playerSeconds, data_.constants.sparkTrigger, course_.count(), [this, car](const core::Vec4& origin, const core::Vec4& direction) {
    // The burst takes the library generator's draws whether or not the original would find a free slot (D167); the picture replays the launch from the state before them (D450).
    const SparkBurstEvent burst{static_cast<std::uint32_t>(poolIndexOfRef(car)), origin, core::normalize(direction), state_.libraryRandom};
    core::LibraryRandomStream random{state_.libraryRandom};
    for (std::int32_t draw = 0; draw < kSparkBurstDraws; ++draw) (void)random.value();
    state_.libraryRandom = random.state;
    events_.sparkBursts.push_back(burst);
  });
}

void BoundTree::fadeTrails() {
  static_assert(kPlayerTable == kStatusSlotsMax && kStatusSlotsMax <= kTrailSlots, "a trail record for each status slot");
  std::array<std::int8_t, kStatusSlotsMax> indices{};
  for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = state_.status[i].index;
  if (!stepTrailFade(state_.words.trailCounter, statusSlotsListed(indices), state_.facts.trailLevels)) bound::fail("fadeTrails", "more status slots than the trail table holds");
}

}  // namespace kamata::sim
