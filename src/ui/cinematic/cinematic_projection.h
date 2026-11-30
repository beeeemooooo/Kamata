#pragma once
// The projection the cinematic's 2D parts build with `0x2CAA08` (the lens, the two axis scales, the screen's centre 2048, the near and far planes and the depth range, docs/behaviour/cinematic.md 4.5, 4.6): the flare and the
// cards' perspective grid each call it with their own numbers. One function, so the matrix is written once. The particles' `0x220A90` is another matrix (the race's scales and a view of the camera) and is not this one.
#include "core/vec4.h"

namespace kamata::ui {

struct CinematicProjection {
  float lens = 0.0f;
  float xScale = 0.0f, yScale = 0.0f;
  float nearPlane = 0.0f, farPlane = 0.0f;
  float depthMin = 0.0f, depthMax = 0.0f;   // the chip's depth range, which the matrix's depth terms map the planes to
};

// The lens times each scale across and down, the screen's centre in row 2 with the depth term, `w` taken from the view's depth, and the depth scale in row 3. It equals the game's lens matrix multiplied by its planes matrix:
// the product only adds exact zeros and ones, so the closed form is the same floats.
core::Mat4 cinematicProjectionMatrix(const CinematicProjection& p);

}  // namespace kamata::ui
