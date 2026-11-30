#pragma once
// The game's own numbers the effects' picture reads (docs/behaviour/render-sparks.md 2): floats of the executable's data section that no code stores, read once at load and handed to the renderer
// with the scene (`assets::RenderAssets::effects`, `render::Scene::effects`). The sparks' three launch words are `SparkConstants` (spark_launch.h, which the V1 test layer also reads from its guest).
#include "view/effects/spark_launch.h"

namespace kamata::view {

struct EffectConstants {
  SparkConstants launch;   // the launch's divisors and offset
  float gravity = 0.0f;    // gp - 0x6CA4 (0.09): what a spark's velocity y grows by in a frame (y runs down)
  float velocityFloor = 0.0f;   // gp - 0x6CA8 (-1.3): the lowest y velocity a secondary spark is launched with (the highest it goes up)
  float referenceFocal = 0.0f;  // gp - 0x6CAC (530): the focal length the draw's distance limits are given at; they scale with the camera's
};

}  // namespace kamata::view
