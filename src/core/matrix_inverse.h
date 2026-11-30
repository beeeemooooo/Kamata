#pragma once
// The inverse of a rotation matrix with a translation row, as the game's vector library makes it (0x2CA360, sceVu0InversMatrix): the 3 x 3 turned over (transposed), its w lanes zero, and the
// translation row the old one's x, y, z lanes carried through the transposed rows and negated (rows summed in order, each product rounded), its w lane the old one's. Plain float in the
// game's order (docs/behaviour/arithmetic.md).
#include "core/vec4.h"

namespace kamata::core {

inline Mat4 inverseOfFrame(const Mat4& m) {
  Mat4 out;
  out.row[0] = {m.row[0].x, m.row[1].x, m.row[2].x, 0.0f};
  out.row[1] = {m.row[0].y, m.row[1].y, m.row[2].y, 0.0f};
  out.row[2] = {m.row[0].z, m.row[1].z, m.row[2].z, 0.0f};
  const Vec4& t = m.row[3];
  const auto lane = [&](float r0, float r1, float r2) { return (r0 * t.x + r1 * t.y) + r2 * t.z; };
  out.row[3] = {0.0f - lane(out.row[0].x, out.row[1].x, out.row[2].x), 0.0f - lane(out.row[0].y, out.row[1].y, out.row[2].y), 0.0f - lane(out.row[0].z, out.row[1].z, out.row[2].z), t.w};
  return out;
}

}  // namespace kamata::core
