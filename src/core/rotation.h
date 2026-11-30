#pragma once
// Rotation matrices about the three axes, as the game builds them (ports of 0x2CA568 and the three functions that call it:
// 0x2CA5E0 about z, 0x2CA680 about x, 0x2CA720 about y). The sine and cosine are not the library's: the game uses a short
// polynomial of an angle brought into [-pi/2, pi/2], and takes the other one as sqrt(1 - s^2) with the sign of the angle.
// The result is bit-exact with the original for every angle (V0, wide and full inputs included), but it approximates the sine
// only for angles in [-pi, pi]; do not add a reduction. The game's three copies of pi/2 (globals at gp-0x6BB4, -0x6BB0 and
// -0x6BAC, all 0x3FC90FDB) are `kHalfPi`, and the four coefficients are the game's table at 0x316D40; both are checked
// against the snapshot by V1, which fails if they ever differ.
// Each product is one float operation in the original's order (core/vec4.h `transform` applies the matrix to a row).
// The `0.0f +` and `0.0f -` terms are the original's additions of a signed zero to the result: they decide the sign of a
// zero result (behaviour/arithmetic.md 3.10).
#include <bit>
#include <cmath>

#include "core/angle.h"
#include "core/vec4.h"

namespace kamata::core {

struct SinCos {
  float sine;
  float cosine;
};

// 0x2CA568 with the angle prepared by its callers: `x` in [-pi/2, pi/2], `negativeAngle` the sign of the original angle.
// The coefficients of x^3, x^5, x^7, x^9 are the game's, as the bit patterns of its table at 0x316D40. The first result is
// the sine of the original angle, the second the cosine (the polynomial's value of x = pi/2 - angle).
inline SinCos polynomialSinCos(float x, bool negativeAngle) {
  const float c9 = std::bit_cast<float>(0x362E9C14u), c7 = std::bit_cast<float>(0xB94FB21Fu);
  const float c5 = std::bit_cast<float>(0x3C08873Eu), c3 = std::bit_cast<float>(0xBE2AAAA4u);
  const float x2 = x * x;
  const float t3 = (c3 * x) * x2;
  const float t5 = ((c5 * x) * x2) * x2;
  const float t7 = (((c7 * x) * x2) * x2) * x2;
  const float t9 = ((((c9 * x) * x2) * x2) * x2) * x2;
  const float s = (((x + t3) + t5) + t7) + t9;
  const float magnitude = squareRootInstruction(std::fabs(1.0f - s * s));
  return {negativeAngle ? 0.0f - magnitude : 0.0f + magnitude, 0.0f + s};
}

// The angle prepared as the callers do: pi/2 - angle (pi/2 + angle for a negative one).
inline SinCos sinCosOfAngle(float angle) {
  const bool negative = angle < 0.0f;
  return polynomialSinCos(negative ? kHalfPi + angle : kHalfPi - angle, negative);
}

// The rotation matrices, as rows. The zeros are the original's positive zeros.
inline Mat4 rotationZ(float angle) {
  const SinCos a = sinCosOfAngle(angle);
  return {{{a.cosine, a.sine, 0.0f, 0.0f}, {0.0f - a.sine, a.cosine, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
}
inline Mat4 rotationX(float angle) {
  const SinCos a = sinCosOfAngle(angle);
  return {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, a.cosine, a.sine, 0.0f}, {0.0f, 0.0f - a.sine, a.cosine, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
}
inline Mat4 rotationY(float angle) {
  const SinCos a = sinCosOfAngle(angle);
  return {{{a.cosine, 0.0f, 0.0f - a.sine, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {a.sine, 0.0f, a.cosine, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
}

// 0x2CA5E0, 0x2CA680, 0x2CA720 apply a rotation to a matrix: each row of `m` through `rotation` (core/vec4.h `transform`).
inline Mat4 rotateRows(const Mat4& rotation, const Mat4& m) {
  return {{transform(rotation, m.row[0]), transform(rotation, m.row[1]), transform(rotation, m.row[2]), transform(rotation, m.row[3])}};
}

// The rotation about y by `angle` as a matrix of its own (the identity turned by 0x2CA720).
inline Mat4 turnedAboutY(float angle) { return rotateRows(rotationY(angle), identity()); }
inline Mat4 turnedAboutX(float angle) { return rotateRows(rotationX(angle), identity()); }

// The turn by a yaw about y and then a pitch about x (the identity turned by 0x2CA720 and then 0x2CA680), and its inverse, the identity
// turned about x by minus the pitch and then about y by minus the yaw.
inline Mat4 yawPitchTurn(float pitch, float yaw) { return rotateRows(rotationX(pitch), turnedAboutY(yaw)); }
inline Mat4 yawPitchInverse(float pitch, float yaw) { return rotateRows(rotationY(-yaw), rotateRows(rotationX(-pitch), identity())); }

// The identity turned about z by minus the third angle, about x by minus the first and about y by minus the second (the lanes are the angles
// about x, y and z), and the inverse built the other way round: the identity turned about y, x and z by the angles themselves.
inline Mat4 frameOfAngles(const Vec4& angles) {
  return rotateRows(rotationY(-angles.y), rotateRows(rotationX(-angles.x), rotateRows(rotationZ(-angles.z), identity())));
}
inline Mat4 inverseFrameOfAngles(const Vec4& angles) {
  return rotateRows(rotationZ(angles.z), rotateRows(rotationX(angles.x), rotateRows(rotationY(angles.y), identity())));
}

// The pair of frames the game builds from an angle about x and one about z: the identity turned about x by minus the first and then
// about z by minus the second, and the identity turned about z by the second and then about x by the first (its inverse).
struct XZFrames {
  Mat4 to, from;
};

inline XZFrames xzFrames(float aboutX, float aboutZ) {
  return {rotateRows(rotationZ(-aboutZ), rotateRows(rotationX(-aboutX), identity())),
          rotateRows(rotationX(aboutX), rotateRows(rotationZ(aboutZ), identity()))};
}

}  // namespace kamata::core
