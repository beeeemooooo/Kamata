#include "render/menu/menu_camera.h"

#include <cmath>

#include "core/trig.h"

namespace kamata::render::menu {

Matrix identity() {
  Matrix r;
  for (int i = 0; i < 4; ++i) r.m[i][i] = 1.0f;
  return r;
}

Matrix multiply(const Matrix& a, const Matrix& b) {
  Matrix r;
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      float sum = 0;
      for (int k = 0; k < 4; ++k) sum += a.m[i][k] * b.m[k][j];
      r.m[i][j] = sum;
    }
  }
  return r;
}

// [assumed: the usual signs of that library; the picture is checked against the stock frame]
Matrix rotatedX(const Matrix& m, float a) {
  Matrix r = identity();
  const float c = core::gameCos(a), s = core::gameSin(a);
  r.m[1][1] = c, r.m[1][2] = s, r.m[2][1] = -s, r.m[2][2] = c;
  return multiply(m, r);
}
Matrix rotatedY(const Matrix& m, float a) {
  Matrix r = identity();
  const float c = core::gameCos(a), s = core::gameSin(a);
  r.m[0][0] = c, r.m[0][2] = -s, r.m[2][0] = s, r.m[2][2] = c;
  return multiply(m, r);
}
Matrix rotatedZ(const Matrix& m, float a) {
  Matrix r = identity();
  const float c = core::gameCos(a), s = core::gameSin(a);
  r.m[0][0] = c, r.m[0][1] = s, r.m[1][0] = -s, r.m[1][1] = c;
  return multiply(m, r);
}

Matrix projection(const std::array<float, 9>& p, bool mirrored) {
  const float focal = p[0];
  const float negNear = -p[7];
  const float spread = negNear + p[8];
  Matrix r;
  r.m[0][0] = mirrored ? -p[1] : p[1];
  r.m[1][1] = p[2];
  r.m[2][0] = p[3] / focal;
  r.m[2][1] = p[4] / focal;
  r.m[2][2] = ((negNear * p[6] + p[8] * p[5]) / spread) / focal;
  r.m[2][3] = 1.0f / focal;
  r.m[3][2] = ((p[8] * p[7] * (-p[5] + p[6])) / spread) / focal;
  return r;
}

Matrix camera(const std::array<float, 7>& c) {
  Matrix m = identity();
  m = rotatedY(m, -c[1]);
  m = rotatedX(m, -c[0]);
  m = rotatedZ(m, -c[2]);
  const float t[3] = {-c[4], -c[5], -c[6]};
  for (int j = 0; j < 3; ++j) m.m[3][j] = t[0] * m.m[0][j] + t[1] * m.m[1][j] + t[2] * m.m[2][j];
  return m;
}

float fixed4(float v) { return std::trunc(v * 16.0f) / 16.0f; }

}  // namespace kamata::render::menu
