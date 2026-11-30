#pragma once
// The course's triangles as a bounding-volume tree on the CPU (K9 RT2): the one question the frame builder asks of the course, "does anything of the course lie between this point and the sun?". It decides, per car, whether the
// game's stencil shadow volume stays (the course blocks the sun: under a bridge or an overpass) or the ray-traced shadow replaces it. Made once by the scene's load (`chooseRayTracing`), from the same triangles the course's
// acceleration structure holds (`RtGeometryTable`'s course variant), so the CPU and the GPU see one course. Pure and deterministic: no threads, no GPU.
#include <cstdint>
#include <memory>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render {

class RtGeometryTable;

class RtCourseOccluder {
 public:
  // The tree of the course's opaque and alpha-tested ranges of `table` (its Course variant); null when the table has no course.
  static std::shared_ptr<const RtCourseOccluder> make(const Scene& scene, const RtGeometryTable& table);

  // Whether any triangle is hit by the ray `origin + t * direction`, 0 < t < `length` (`direction` need not be normalised; `length` is in its units). Two-sided.
  bool blocked(const float origin[3], const float direction[3], float length) const;

  std::size_t triangleCount() const { return triangles_.size(); }

 private:
  struct Triangle {
    float a[3], edge1[3], edge2[3];
  };
  struct Node {
    float lower[3], upper[3];
    std::uint32_t first = 0;   // a leaf: its first triangle; an inner node: the right child's index (the left child follows the node)
    std::uint32_t count = 0;   // a leaf: its triangle count; 0 for an inner node
  };
  friend struct OccluderBuilder;   // (rt_occluder.cpp)

  std::vector<Triangle> triangles_;
  std::vector<Node> nodes_;
};

}  // namespace kamata::render
