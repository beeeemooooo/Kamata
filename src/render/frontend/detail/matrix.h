#pragma once
// The two matrix operations the frontend needs beyond core's: a translation, and the composition of two row matrices (internal to the frontend).
#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::render::detail {

inline core::Mat4 translation(float x, float y, float z) {
  core::Mat4 m = core::identity();
  m.row[3] = {x, y, z, 1.0f};
  return m;
}

inline core::Mat4 translation(const core::Vec4& v) { return translation(v.x, v.y, v.z); }

// The matrix that does `first` and then `second` to a row vector (each row of `first` carried through `second`).
inline core::Mat4 concat(const core::Mat4& first, const core::Mat4& second) { return core::rotateRows(second, first); }

}  // namespace kamata::render::detail
