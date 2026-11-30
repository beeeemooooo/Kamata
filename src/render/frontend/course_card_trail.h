#pragma once
// The course card's trail for one tick (K8 U6, docs/status/k8/u6-course-card-trail.md; `0x27E0B8`): what the game draws into its two frame buffers that last from tick to tick, page 0x15E (A) and page 0x118
// (B), in the GS's order (the code links each chunk at the head of its ordering slot, `0x21F9C0`, so the GS runs them in reverse of the calls). Each tick a buffer is first blended toward its tint (a sprite of the
// colour over the whole buffer, `0x259D98(colour, 1)`: `Cd + ((Cs - Cd) * As >> 7)`), then its triangles are drawn over it. The screen shows B, then A at 0x60 / 0x80 (the 2D layer's composites, which name the
// buffers by `kBoundPicture0` and `kBoundPicture1`). Plain data, made by the menus' layer builder and drawn by the trail pass; no graphics API.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::render {

// A corner on the game's 640 x 448 screen (the layer's space before a piece is anchored), its GS z (B's triangles test it, GEQUAL) and its colour as the GS takes it: red | green << 8 | blue << 16 | alpha << 24,
// the alpha 0 to 0x80.
struct CourseCardTrailVertex {
  float x = 0.0f, y = 0.0f;
  std::uint32_t z = 0;
  std::uint32_t colour = 0;
};

struct CourseCardTrailTriangle {
  std::array<CourseCardTrailVertex, 3> corners;
};

// One buffer's tick: the tint (the colour word as above; its alpha is the blend's weight over 128), then the triangles, alpha blended (`(Cs - Cd) * As + Cd`), in order.
struct CourseCardTrailBuffer {
  std::uint32_t tint = 0;
  std::vector<CourseCardTrailTriangle> triangles;
};

// The tick's record. `drawn` is false when the frame has no card view (nothing to advance). `reset` is the card's first tick (`0x266490` calls `0x27DF70`, which clears both buffers to black).
// `a` holds the parts model's flagged parts (no z test); `b` the route, z tested GEQUAL against the tint's z of 1 and written.
// `width` is the buffers' width on the game's scale: the layer's (ours, owner playtest 9: on a layer wider than 4:3 the card's view covers the whole layer, as the game's covers its whole screen; the corners are
// then on that layer, the 640-wide screen centred in it). 640 on a 4:3 layer.
struct CourseCardTrail {
  bool drawn = false;
  bool reset = false;
  CourseCardTrailBuffer a, b;
  float width = 640.0f;
};

// The z the tint's sprite leaves over B (`0x259D98` sends z 1): the route's triangles must reach it to be drawn.
inline constexpr std::uint32_t kCourseCardTintZ = 1;

// The most triangles a buffer takes in one tick (the trail pass's buffers are sized by it; a record over it is refused, never cut). A's flagged parts reach about 19,000 vertices a tick on the disc's scenes.
inline constexpr std::size_t kMaxCourseCardTrailTriangles = 32768;   // 6.3 MB of corners a frame slot for both buffers
inline constexpr bool withinCapacity(const CourseCardTrail& trail) {
  return trail.a.triangles.size() <= kMaxCourseCardTrailTriangles && trail.b.triangles.size() <= kMaxCourseCardTrailTriangles;
}

// The value-by-value hash (unit goldens).
std::uint64_t hashCourseCardTrail(const CourseCardTrail& trail);

}  // namespace kamata::render
