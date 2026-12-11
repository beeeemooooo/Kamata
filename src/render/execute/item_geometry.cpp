#include "render/execute/item_geometry.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <vector>

namespace kamata::render {

namespace {

// A triangle of an item, for `itemOverlapsItselfInPlane`: its corners, its plane's normal (not of unit length; `length` is its) and its box.
struct PlaneTriangle {
  double corner[3][3];
  double normal[3];
  double length;
  double lo[3], hi[3];
};

// The item's triangles that cover anything (one with no area draws no pixel). False for an index past the mesh's or a corner that is not finite.
bool planeTrianglesOf(const SceneMesh& mesh, const MeshItem& item, std::vector<PlaneTriangle>& triangles) {
  if (item.firstIndex > mesh.indices.size() || item.indexCount > mesh.indices.size() - item.firstIndex) return false;
  const std::span<const std::uint32_t> indices = std::span<const std::uint32_t>(mesh.indices).subspan(item.firstIndex, item.indexCount);
  for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
    PlaneTriangle t{};
    for (int k = 0; k < 3; ++k) {
      if (indices[i + k] >= mesh.vertices.size()) return false;
      for (int a = 0; a < 3; ++a) {
        t.corner[k][a] = double{mesh.vertices[indices[i + k]].position[a]};
        if (!std::isfinite(t.corner[k][a])) return false;
      }
    }
    double e1[3], e2[3];
    for (int a = 0; a < 3; ++a) {
      e1[a] = t.corner[1][a] - t.corner[0][a];
      e2[a] = t.corner[2][a] - t.corner[0][a];
      t.lo[a] = std::min({t.corner[0][a], t.corner[1][a], t.corner[2][a]});
      t.hi[a] = std::max({t.corner[0][a], t.corner[1][a], t.corner[2][a]});
    }
    t.normal[0] = e1[1] * e2[2] - e1[2] * e2[1];
    t.normal[1] = e1[2] * e2[0] - e1[0] * e2[2];
    t.normal[2] = e1[0] * e2[1] - e1[1] * e2[0];
    t.length = std::sqrt(t.normal[0] * t.normal[0] + t.normal[1] * t.normal[1] + t.normal[2] * t.normal[2]);
    if (t.length > 0.0) triangles.push_back(t);
  }
  return true;
}

// Whether every corner of `b` is within `reach` of `a`'s plane.
bool liesInPlaneOf(const PlaneTriangle& a, const PlaneTriangle& b, double reach) {
  for (int k = 0; k < 3; ++k) {
    double d = 0.0;
    for (int n = 0; n < 3; ++n) d += a.normal[n] * (b.corner[k][n] - a.corner[0][n]);
    if (std::abs(d) > reach * a.length) return false;
  }
  return true;
}

// Whether two triangles of one plane share more than an edge or a corner, seen along the plane's greatest axis `drop`: no edge of either separates them at all (the separating axes of two convex shapes). Two that share an edge or a corner have those corners' own
// projections equal, bit for bit, so they are separated; a corner that lies on the other's edge only to a rounding (a T-junction) may count as meeting, which keeps the item's pair.
bool interiorsMeet(const PlaneTriangle& a, const PlaneTriangle& b, int drop) {
  const int x = (drop + 1) % 3, y = (drop + 2) % 3;
  for (const PlaneTriangle* of : {&a, &b}) {
    for (int k = 0; k < 3; ++k) {
      const double ax = -(of->corner[(k + 1) % 3][y] - of->corner[k][y]), ay = of->corner[(k + 1) % 3][x] - of->corner[k][x];
      if (ax == 0.0 && ay == 0.0) continue;
      double aLo = std::numeric_limits<double>::infinity(), aHi = -aLo, bLo = aLo, bHi = -aLo;
      for (int c = 0; c < 3; ++c) {
        const double pa = a.corner[c][x] * ax + a.corner[c][y] * ay, pb = b.corner[c][x] * ax + b.corner[c][y] * ay;
        aLo = std::min(aLo, pa), aHi = std::max(aHi, pa), bLo = std::min(bLo, pb), bHi = std::max(bHi, pb);
      }
      if (aHi <= bLo || bHi <= aLo) return false;
    }
  }
  return true;
}


// Whether the boxes of two triangles come within `reach` of each other on every axis.
bool boxesNear(const PlaneTriangle& a, const PlaneTriangle& b, double reach) {
  for (int n = 0; n < 3; ++n)
    if (a.hi[n] < b.lo[n] - reach || b.hi[n] < a.lo[n] - reach) return false;
  return true;
}

// The axis a plane's normal is greatest along: the plane is looked at along it.
int greatestAxis(const double normal[3]) {
  const double x = std::abs(normal[0]), y = std::abs(normal[1]), z = std::abs(normal[2]);
  return x >= y && x >= z ? 0 : y >= z ? 1 : 2;
}

// Whether two triangles are of one plane (either's corners within `reach` of the other's plane) and cover a common part of it.
bool overlapInPlane(const PlaneTriangle& a, const PlaneTriangle& b, double reach) {
  const bool inPlaneOfA = liesInPlaneOf(a, b, reach);
  if (!inPlaneOfA && !liesInPlaneOf(b, a, reach)) return false;
  return interiorsMeet(a, b, greatestAxis(inPlaneOfA ? a.normal : b.normal));
}

}  // namespace

bool itemOverlapsItselfInPlane(const SceneMesh& mesh, const MeshItem& item) {
  std::vector<PlaneTriangle> triangles;
  if (!planeTrianglesOf(mesh, item, triangles) || triangles.size() > kMostOverlapTriangles) return true;
  double extent = 0.0;
  for (const PlaneTriangle& t : triangles)
    for (int a = 0; a < 3; ++a) extent = std::max(extent, std::max(std::abs(t.lo[a]), std::abs(t.hi[a])));
  // Two triangles nearer one plane than `reach` are taken as of one plane: a ten-thousandth of the item's farthest coordinate, in the mesh's own space (the world's for the items this is asked of: the course's and the
  // sky's are drawn with the identity, course_draws.cpp), some 1600 steps of a float there, far more than any rounding of the depth: an item is rather kept as a pair than not.
  const double reach = extent * 1e-4;
  for (std::size_t i = 0; i < triangles.size(); ++i) {
    for (std::size_t j = i + 1; j < triangles.size(); ++j) {
      if (boxesNear(triangles[i], triangles[j], reach) && overlapInPlane(triangles[i], triangles[j], reach)) return true;
    }
  }
  return false;
}

}  // namespace kamata::render
