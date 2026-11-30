#pragma once
// What the frontend carries from one frame to the next (docs/behaviour/render-frontend.md 4): the facts it drew with, as interpolated, and the
// unjittered matrices and jitter of that frame, so that a motion vector spans the last frame to this one (not two ticks: at 240 Hz on 60 ticks a
// vector between ticks would be four times too long). State in the replay's sense (PLAN 7.1): the value of a frame depends on it and on nothing else
// that is not an argument. A history that is not `valid` (the first frame, after a reset) behaves as a cut.
#include "core/vec4.h"
#include "view/view_facts.h"

namespace kamata::render {

struct FrameHistory {
  bool valid = false;
  view::ViewFacts drawn;                        // the facts of the last frame, after the interpolation
  core::Mat4 unjitteredViewProjection;
  core::Mat4 unjitteredSkyViewProjection;
  float jitterX = 0.0f, jitterY = 0.0f;         // the last frame's offset, in clip units
};

}  // namespace kamata::render
