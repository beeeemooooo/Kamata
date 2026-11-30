#pragma once
// The two words the camera path's shake keeps from one tick to the next (the game's gp - 0x6A44 and gp - 0x6A40, sim/shot_shake.h): the smoothed offsets the last shaking tick left. The game has one pair for the
// whole run of the program, so the flow that carries the library's random stream (flow/flow.h) carries this pair too, from one race or demo to the next.
namespace kamata::core {

struct ShakePair {
  float x = 0.0f, y = 0.0f;
};

}  // namespace kamata::core
