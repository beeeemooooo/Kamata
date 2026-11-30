#include "render/frontend/rt_occluder.h"

#include <algorithm>
#include <cmath>

#include "core/contract.h"
#include "render/frontend/rt_frame.h"

namespace kamata::render {

namespace {

constexpr std::uint32_t kLeafTriangles = 4;

struct Bounds {
  float lower[3] = {1e30f, 1e30f, 1e30f};
  float upper[3] = {-1e30f, -1e30f, -1e30f};
  void grow(const float p[3]) {
    for (int k = 0; k < 3; ++k) {
      lower[k] = std::min(lower[k], p[k]);
      upper[k] = std::max(upper[k], p[k]);
    }
  }
};

}  // namespace

struct OccluderBuilder {
  struct Item {
    float a[3], b[3], c[3], centre[3];
  };
  std::vector<Item> items;
  std::vector<std::uint32_t> order;
  RtCourseOccluder& out;

  explicit OccluderBuilder(RtCourseOccluder& o) : out(o) {}

  void build(std::uint32_t begin, std::uint32_t end) {
    const auto index = static_cast<std::uint32_t>(out.nodes_.size());
    out.nodes_.emplace_back();
    Bounds box, centres;
    for (std::uint32_t i = begin; i < end; ++i) {
      const Item& t = items[order[i]];
      box.grow(t.a);
      box.grow(t.b);
      box.grow(t.c);
      centres.grow(t.centre);
    }
    for (int k = 0; k < 3; ++k) {
      out.nodes_[index].lower[k] = box.lower[k];
      out.nodes_[index].upper[k] = box.upper[k];
    }
    int axis = 0;
    for (int k = 1; k < 3; ++k) {
      if (centres.upper[k] - centres.lower[k] > centres.upper[axis] - centres.lower[axis]) axis = k;
    }
    if (end - begin <= kLeafTriangles || centres.upper[axis] <= centres.lower[axis]) {
      out.nodes_[index].first = begin;
      out.nodes_[index].count = end - begin;
      return;
    }
    const std::uint32_t middle = begin + (end - begin) / 2;
    std::nth_element(order.begin() + begin, order.begin() + middle, order.begin() + end, [&](std::uint32_t l, std::uint32_t r) {
      const float cl = items[l].centre[axis], cr = items[r].centre[axis];
      return cl != cr ? cl < cr : l < r;   // (a total order: the same tree on every compiler)
    });
    build(begin, middle);
    out.nodes_[index].first = static_cast<std::uint32_t>(out.nodes_.size());   // the right child
    build(middle, end);
  }
};

std::shared_ptr<const RtCourseOccluder> RtCourseOccluder::make(const Scene& scene, const RtGeometryTable& table) {
  const std::optional<std::uint32_t> variant = table.variantOf(RtKind::Course, 0, 0, 0);
  if (!variant) return nullptr;
  auto made = std::make_shared<RtCourseOccluder>();
  OccluderBuilder builder(*made);
  for (const RtGeometry& g : table.structures[table.variants[*variant].structure].geometries) {
    const SceneMesh& mesh = scene.meshes[static_cast<std::size_t>(g.mesh)];
    for (std::uint32_t i = g.firstIndex; i + 2 < g.firstIndex + g.indexCount; i += 3) {
      const SceneVertex* v[3] = {&mesh.vertices[mesh.indices[i]], &mesh.vertices[mesh.indices[i + 1]], &mesh.vertices[mesh.indices[i + 2]]};
      OccluderBuilder::Item t;
      for (int k = 0; k < 3; ++k) {
        t.a[k] = v[0]->position[k];
        t.b[k] = v[1]->position[k];
        t.c[k] = v[2]->position[k];
        t.centre[k] = (t.a[k] + t.b[k] + t.c[k]) * (1.0f / 3.0f);
      }
      builder.items.push_back(t);
    }
  }
  if (builder.items.empty()) return nullptr;
  builder.order.resize(builder.items.size());
  for (std::uint32_t i = 0; i < builder.order.size(); ++i) builder.order[i] = i;
  builder.build(0, static_cast<std::uint32_t>(builder.order.size()));
  made->triangles_.reserve(builder.order.size());
  for (const std::uint32_t o : builder.order) {
    const OccluderBuilder::Item& t = builder.items[o];
    Triangle tri;
    for (int k = 0; k < 3; ++k) {
      tri.a[k] = t.a[k];
      tri.edge1[k] = t.b[k] - t.a[k];
      tri.edge2[k] = t.c[k] - t.a[k];
    }
    made->triangles_.push_back(tri);
  }
  return made;
}

namespace {

// Whether the ray crosses the box between 0 and `length` (the slab test; `inverse` is 1 over the direction, infinite for a zero lane).
bool crosses(const float lower[3], const float upper[3], const float origin[3], const float inverse[3], float length) {
  float tNear = 0.0f, tFar = length;
  for (int k = 0; k < 3; ++k) {
    float t0 = (lower[k] - origin[k]) * inverse[k], t1 = (upper[k] - origin[k]) * inverse[k];
    if (std::isnan(t0)) t0 = -1e30f;   // (a zero direction lane with the origin on the plane)
    if (std::isnan(t1)) t1 = 1e30f;
    if (t0 > t1) std::swap(t0, t1);
    tNear = std::max(tNear, t0);
    tFar = std::min(tFar, t1);
    if (tNear > tFar) return false;
  }
  return true;
}

}  // namespace

bool RtCourseOccluder::blocked(const float origin[3], const float direction[3], float length) const {
  if (nodes_.empty()) return false;
  float inverse[3];
  for (int k = 0; k < 3; ++k) inverse[k] = direction[k] != 0.0f ? 1.0f / direction[k] : 1e30f;
  std::uint32_t stack[64];
  int top = 0;
  stack[top++] = 0;
  while (top > 0) {
    const Node& n = nodes_[stack[--top]];
    if (!crosses(n.lower, n.upper, origin, inverse, length)) continue;
    if (n.count == 0) {
      if (top > 62) core::contractViolation("the course occluder's tree is deeper than its traversal stack");   // (a median split of N triangles is about log2(N / 4) deep: 17 for a course)
      stack[top++] = n.first;
      stack[top++] = static_cast<std::uint32_t>(&n - nodes_.data()) + 1;
      continue;
    }
    for (std::uint32_t i = n.first; i < n.first + n.count; ++i) {   // Moller-Trumbore, two-sided
      const Triangle& t = triangles_[i];
      const float* e1 = t.edge1;
      const float* e2 = t.edge2;
      const float px = direction[1] * e2[2] - direction[2] * e2[1];
      const float py = direction[2] * e2[0] - direction[0] * e2[2];
      const float pz = direction[0] * e2[1] - direction[1] * e2[0];
      const float det = e1[0] * px + e1[1] * py + e1[2] * pz;
      if (std::fabs(det) < 1e-9f) continue;
      const float inv = 1.0f / det;
      const float tx = origin[0] - t.a[0], ty = origin[1] - t.a[1], tz = origin[2] - t.a[2];
      const float u = (tx * px + ty * py + tz * pz) * inv;
      if (u < 0.0f || u > 1.0f) continue;
      const float qx = ty * e1[2] - tz * e1[1], qy = tz * e1[0] - tx * e1[2], qz = tx * e1[1] - ty * e1[0];
      const float v = (direction[0] * qx + direction[1] * qy + direction[2] * qz) * inv;
      if (v < 0.0f || u + v > 1.0f) continue;
      const float d = (e2[0] * qx + e2[1] * qy + e2[2] * qz) * inv;
      if (d > 0.0f && d < length) return true;
    }
  }
  return false;
}

}  // namespace kamata::render
