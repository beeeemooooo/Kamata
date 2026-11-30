#include "sim/step.h"

#include "sim/bound_tree.h"

namespace kamata::sim {

void step(SimState& state, const SimData& data, Events& events, ReplayTape* tape) { BoundTree(state, data, events, tape).tick(); }

}  // namespace kamata::sim
