#include "sim/particle_step.h"

#include "sim/bound_support.h"
#include "sim/particle_ageing.h"
#include "sim/random.h"

namespace kamata::sim {

void stepParticles(SimState& state, const SimData& data) {
  RandomStream random{state.words.randomFirst, data.constants.streamDrawDivisor};
  stepParticleAgeing(
      state.particles, [&](std::uint32_t ref) { return ParticleOwner{bound::poolCar(state, ref), bound::poolBody(data, ref)}; }, data.constants.particles.tints,
      data.constants.particles.ageing, data.constants.timeStep, random);
  state.words.randomFirst = random.state;
}

}  // namespace kamata::sim
