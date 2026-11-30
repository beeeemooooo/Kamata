#pragma once
// The camera's near and far distances and vertical field of view, recovered from a frame's unjittered view-projection matrix: what a vendor's temporal resolve wants beside the
// depth buffer (FSR 2 turns the depth into a view-space distance with them) and the stream does not carry. The frontend's projection is the game's: row vectors, reversed-Z
// (1 at the near plane, 0 at the far one), w the view-space distance along the camera's forward axis up to one scale factor.
#include "core/vec4.h"

namespace kamata::render {

struct CameraRange {
  bool valid = false;           // the matrix is a perspective projection of that form (its z column is a scale of its w column plus an offset)
  float nearPlane = 0.0f;       // distance in the world's units
  float farPlane = 0.0f;        // the same; 0 when the depth is infinite (a projection with no far plane: `farIsInfinite`)
  bool farIsInfinite = false;
  float verticalFov = 0.0f;     // radians
};

// How: with row vectors, clip = p * M, so a world point's clip z and w are linear in it: z' = (p . c2) + m[3][2] and w' = (p . c3) + m[3][3] with c2, c3 the matrix's third and
// fourth columns. A projection has z' = A w' + B for every point, so c2 = A c3 (the xyz parts) and the offsets differ by B: A = (c2 . c3) / (c3 . c3), B = m[3][2] - A m[3][3].
// The depth z'/w' = A + B / w' is 1 at the near plane (w' = B / (1 - A)) and 0 at the far one (w' = -B / A), and w' = k d with d the distance along the forward axis and k = |c3|.
// The vertical field of view: y'/w' = (|c1| / k) (y / d) at the view's edge, so cot(fov / 2) = |c1| / k.
CameraRange cameraRangeOf(const core::Mat4& viewProjection);

}  // namespace kamata::render
