#pragma once
// The draw frames of the pool's cars for one tick (`CarDrawFrames`, car_draw_frame.h), made from the state the tick's race step left and the race's data (register D81).
#include "sim/car_draw_frame.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// `carDrawFrame` of each car of the pool (the pose and the wheels' anchors from its angles, body position and wheels' ride values over its model's build), and what the picture reads of the car's data beside
// them: each wheel's aim, the shadow's frame and the car's status record number. Stamped `previousSerial + 1`. Throws `SimFault` when the arctangent table is not the game's (the aim and the shadow read it).
CarDrawFrames carDrawFrames(const SimState& state, const SimData& data, std::uint64_t previousSerial);

}  // namespace kamata::sim
