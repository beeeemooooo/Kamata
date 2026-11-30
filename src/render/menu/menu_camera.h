#pragma once
// The menus' 3D camera as pure arithmetic (shared by the dot lattice `0x275AA8` and the course card's scene `0x259098`): the game's row-vector matrices, the camera matrix `0x220C88` from the block
// `0x1DE0E10`, the projection `0x220A90` / `0x220B88` from the block `0x1DE0CB0`, and the chip's fixed-point output. The game's own sine and cosine (core/trig.h), no host maths.
#include <array>

namespace kamata::render::menu {

// A 4 by 4 matrix in the game's row-vector convention (a point is a row, `v * M`): `m[row][column]`.
struct Matrix {
  float m[4][4]{};
};

Matrix identity();
Matrix multiply(const Matrix& a, const Matrix& b);   // a * b: a row of `a` through `b`

// The rotations of the vector-unit library the game's code calls (`0x2CA680` about x, `0x2CA720` about y, `0x2CA5E0` about z): `m * R(angle)`.
Matrix rotatedX(const Matrix& m, float a);
Matrix rotatedY(const Matrix& m, float a);
Matrix rotatedZ(const Matrix& m, float a);

// `0x220A90` (and `0x220B88`, which mirrors x): the projection matrix from the nine floats of the block `0x1DE0CB0`.
Matrix projection(const std::array<float, 9>& p, bool mirrored);

// `0x220C88`: the camera matrix from the seven floats of the block `0x1DE0E10`: the three angles taken the other way about y, x and z, then the position taken the other way and carried through them.
Matrix camera(const std::array<float, 7>& c);

// The chip's float to integer with four fractional bits (truncating), back to a float.
float fixed4(float v);

// A vertex whose w is not above this is behind the camera or on its plane (ours).
inline constexpr float kNearestW = 1e-3f;
// The game's `0x6C0` and `0xF20` less the 2D packets' scaling: the projection's centre (2048) minus these is the screen's centre; y is then doubled (the 2D layer is 448 high, the field 224).
inline constexpr float kScreenOffsetX = 1728.0f, kScreenOffsetY = 1936.0f;

}  // namespace kamata::render::menu
