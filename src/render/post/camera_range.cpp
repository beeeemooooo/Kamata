#include "render/post/camera_range.h"

#include <cmath>

namespace kamata::render {

namespace {

struct Col {
  double x, y, z, w;
};

Col column(const core::Mat4& m, int c) {
  const auto at = [&](int r) -> double {
    const core::Vec4& v = m.row[r];
    return c == 0 ? v.x : c == 1 ? v.y : c == 2 ? v.z : v.w;
  };
  return {at(0), at(1), at(2), at(3)};
}

double dot3(const Col& a, const Col& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

}  // namespace

CameraRange cameraRangeOf(const core::Mat4& viewProjection) {
  CameraRange out;
  const Col c1 = column(viewProjection, 1), c2 = column(viewProjection, 2), c3 = column(viewProjection, 3);
  const double k2 = dot3(c3, c3);
  if (!(k2 > 0.0)) return out;
  const double k = std::sqrt(k2);
  const double a = dot3(c2, c3) / k2;
  // c2 must be A c3 in its xyz part, or the matrix is not the projection described in the header.
  const Col rest{c2.x - a * c3.x, c2.y - a * c3.y, c2.z - a * c3.z, 0.0};
  if (std::sqrt(dot3(rest, rest)) > 1e-4 * std::sqrt(dot3(c2, c2)) + 1e-9) return out;
  const double b = c2.w - a * c3.w;
  const double c1len = std::sqrt(dot3(c1, c1));
  if (!(c1len > 0.0) || !(b != 0.0) || std::fabs(1.0 - a) < 1e-12) return out;
  const double nearW = b / (1.0 - a);
  if (!(nearW > 0.0)) return out;
  out.nearPlane = static_cast<float>(nearW / k);
  if (std::fabs(a) < 1e-9) {
    out.farIsInfinite = true;
  } else {
    const double farW = -b / a;
    if (!(farW > nearW)) return out;
    out.farPlane = static_cast<float>(farW / k);
  }
  out.verticalFov = static_cast<float>(2.0 * std::atan(k / c1len));
  out.valid = true;
  return out;
}

}  // namespace kamata::render
