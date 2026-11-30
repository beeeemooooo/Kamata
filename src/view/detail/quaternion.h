#pragma once
// Internal to the view layer (the renderer takes the interpolated facts, not quaternions). The rotation of a pose, for interpolation only (docs/behaviour/view.md 2): ViewFacts carries the game's matrices, which are exact, and a
// quaternion exists for the length of one `interpolate` call. Plain float arithmetic and one square root, no host sine, cosine or arc
// functions, so the result is the same on every compiler (V7). Pure functions.
#include <cmath>

#include "core/vec4.h"

namespace kamata::view {

struct Quaternion {
  float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
};

namespace quaternion_detail {

inline float lane(const core::Vec4& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
// The element of the rotation in the usual column convention: the game's rows are the matrix's columns.
inline float element(const core::Mat4& m, int row, int column) { return lane(m.row[column], row); }

}  // namespace quaternion_detail

// The quaternion of the rotation in the three upper rows of `m` (the largest of the four candidate terms is the one divided by, so the
// result is stable for every rotation). A rotation has two quaternions, q and -q; this returns whichever the branch gives and `blend` takes
// the nearer sign.
inline Quaternion quaternionOfRotation(const core::Mat4& m) {
  using quaternion_detail::element;
  const float m00 = element(m, 0, 0), m11 = element(m, 1, 1), m22 = element(m, 2, 2);
  const float trace = m00 + m11 + m22;
  Quaternion q;
  if (trace > 0.0f) {
    const float s = std::sqrt(trace + 1.0f) * 2.0f;
    q.w = 0.25f * s;
    q.x = (element(m, 2, 1) - element(m, 1, 2)) / s;
    q.y = (element(m, 0, 2) - element(m, 2, 0)) / s;
    q.z = (element(m, 1, 0) - element(m, 0, 1)) / s;
  } else if (m00 > m11 && m00 > m22) {
    const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
    q.w = (element(m, 2, 1) - element(m, 1, 2)) / s;
    q.x = 0.25f * s;
    q.y = (element(m, 0, 1) + element(m, 1, 0)) / s;
    q.z = (element(m, 0, 2) + element(m, 2, 0)) / s;
  } else if (m11 > m22) {
    const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
    q.w = (element(m, 0, 2) - element(m, 2, 0)) / s;
    q.x = (element(m, 0, 1) + element(m, 1, 0)) / s;
    q.y = 0.25f * s;
    q.z = (element(m, 1, 2) + element(m, 2, 1)) / s;
  } else {
    const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
    q.w = (element(m, 1, 0) - element(m, 0, 1)) / s;
    q.x = (element(m, 0, 2) + element(m, 2, 0)) / s;
    q.y = (element(m, 1, 2) + element(m, 2, 1)) / s;
    q.z = 0.25f * s;
  }
  return q;
}

// The three upper rows of `into` set to the rotation of `q` (a unit quaternion); the row 3 and the w lanes of `into` are not touched.
inline void setRotation(core::Mat4& into, const Quaternion& q) {
  const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
  const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
  const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
  // Rows of the game's matrix are the columns of the usual one.
  into.row[0].x = 1.0f - 2.0f * (yy + zz);
  into.row[0].y = 2.0f * (xy + wz);
  into.row[0].z = 2.0f * (xz - wy);
  into.row[1].x = 2.0f * (xy - wz);
  into.row[1].y = 1.0f - 2.0f * (xx + zz);
  into.row[1].z = 2.0f * (yz + wx);
  into.row[2].x = 2.0f * (xz + wy);
  into.row[2].y = 2.0f * (yz - wx);
  into.row[2].z = 1.0f - 2.0f * (xx + yy);
}

// The normalised blend of two unit quaternions along the shorter arc (`b` is taken with its sign flipped when that is the nearer one). It
// equals the spherical blend at both ends and in the middle of the arc, and differs from it in between by about 0.1 % of the angle
// at the worst point for the half-radian that the pose of a car or of the camera turns in a tick at most (measured in
// tests/v4/view_test.cpp; docs/behaviour/view.md 2: ours).
inline Quaternion blend(const Quaternion& a, const Quaternion& b, float t) {
  const float dot = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
  const float side = dot < 0.0f ? -1.0f : 1.0f;
  const float from = 1.0f - t, to = t * side;
  Quaternion q{from * a.w + to * b.w, from * a.x + to * b.x, from * a.y + to * b.y, from * a.z + to * b.z};
  const float length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  return {q.w / length, q.x / length, q.y / length, q.z / length};
}

}  // namespace kamata::view
