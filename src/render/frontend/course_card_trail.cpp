#include "render/frontend/course_card_trail.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {
namespace {

std::uint64_t mixBuffer(std::uint64_t h, const CourseCardTrailBuffer& buffer) {
  const auto& [tint, triangles] = buffer;
  h = core::mixValue(h, tint);
  h = core::mixValue(h, static_cast<std::uint64_t>(triangles.size()));
  for (const CourseCardTrailTriangle& t : triangles) {
    for (const CourseCardTrailVertex& v : t.corners) {
      const auto& [x, y, z, colour] = v;
      h = core::mixValue(h, x);
      h = core::mixValue(h, y);
      h = core::mixValue(h, z);
      h = core::mixValue(h, colour);
    }
  }
  return h;
}

}  // namespace

std::uint64_t hashCourseCardTrail(const CourseCardTrail& trail) {
  const auto& [drawn, reset, a, b, width] = trail;
  std::uint64_t h = core::kFnvOffset;
  h = core::mixValue(h, drawn);
  h = core::mixValue(h, reset);
  h = mixBuffer(h, a);
  h = mixBuffer(h, b);
  return core::mixValue(h, width);
}

}  // namespace kamata::render
