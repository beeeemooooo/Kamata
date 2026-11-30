#pragma once
// The window glass's reflection (internal to the frontend; docs/behaviour/course-draw-passes.md 6): a batch of the course's program 0xA0 draws the triangles of the batch before it a second time with the
// reflection picture, and shifts that picture's coordinates by an amount the game works out each field from where the camera is, so that the sheen slides over the glass as the camera moves round the
// building. The shift is one pair for the whole batch: the direction from the camera to the batch's point as a yaw and a pitch.
#include "core/vec4.h"

namespace kamata::render::detail {

// What is added to the batch's texture coordinates (in the picture's own unit, 1.0 across it).
struct GlassShift {
  float s = 0.0f;
  float t = 0.0f;
};

// The shift for a batch at `point` seen from `eye`, both in the world (the course's units; only the direction counts). With d = point - eye: the yaw is atan2(|dx|, dz) (0 to pi), taken as its negative
// when dx is not negative, and s is the yaw over two pi, which lies in [-0.5, 0.5]; the pitch is atan2(|dy|, sqrt(dx^2 + dz^2)) (0 to a half pi), taken as its negative when dy is negative (y runs down),
// and t is the pitch over pi. The game then puts s in one turn (the far program a turn on for a negative s, the near one a turn off for a positive one and on for a negative one); the picture repeats
// in u (`convertGlassMaterial`), so a whole turn changes nothing and s is left as it is. (ours: the angles come from the game's own arctangent, `core::arctangent2Core`, not from the vector unit's series; they
// agree to a few units in the last place.)
GlassShift glassShift(const core::Vec4& eye, const float (&point)[3]);

}  // namespace kamata::render::detail
