#pragma once
// 0x2090B8 over the state: the ageing of the particles (particle_ageing.h), which every frame handler (the race's 0x212748, the demo's 0x2191F8, 0x216620) runs right
// before the tree; it draws the game's first random stream. `stepRaceBeforeTree` calls it; the V0 check of the ageing (tests/v1/v0_particle_ageing.cpp) calls it alone.
// Throws `SimFault` for a live particle whose owner names no car or whose kind is outside the tint table.
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

void stepParticles(SimState& state, const SimData& data);

}  // namespace kamata::sim
