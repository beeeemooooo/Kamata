#pragma once
// The course card's 3D view (K8 U6, `0x27E0B8`, `0x259098` and `0x258D08`; docs/formats/COURSE_CARD.md, docs/status/k8/u6-course-card-trail.md): a scene's camera placed on its path and the scene's strips
// projected through the menus' camera (menu_camera.h), as the game does on the vector unit, into screen-space strips. The lists come in the GS's order, which is the reverse of the calls' (`0x21F9C0` links
// each closed chunk at the head of its ordering slot): the flagged parts from the highest down, the base parts 2, 1, 0; within a chunk the strips keep the file's order. Pure arithmetic over the art the
// host converted from the disc.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace kamata::render::menu {

// One scene, converted once by the host from `assets::CourseCardScene`, flat so that it is not copied with the layer's art.
struct MenuCourseCardVertexArt {
  std::array<float, 3> position{};
  std::uint32_t colour = 0;   // red | green << 8 | blue << 16
};
struct MenuCourseCardSceneArt {
  std::vector<std::array<float, 3>> path;                     // the camera path's points
  std::uint32_t pointsPerRow = 0;                              // the camera points a visibility row covers
  std::vector<std::array<std::uint8_t, 16>> rows;              // the near cut, the fade, then 14 part flags
  std::vector<MenuCourseCardVertexArt> vertices;
  std::vector<std::uint32_t> stripStarts;                      // the first vertex of each strip, then the end of the last
  std::vector<std::array<std::uint32_t, 2>> base, parts;       // a part's strips: [first, end)
  std::vector<std::array<std::int16_t, 3>> routeVertices;      // section 1's part 0 (the one `0x258D08` draws)
  std::vector<std::uint32_t> routeStripStarts;                 // its strips' first vertices, then the end of the last
};
struct MenuCourseCardArt {
  std::vector<MenuCourseCardSceneArt> scenes;   // by slot (course + 7 * reverse); an empty scene draws nothing
  std::array<float, 9> projection{};            // the menus' projection block `0x1DE0CB0` (the lattice's), its focal length the card's (512, `0x266490`)
  bool mirrored = false;
  float eyeDrop = 0;                            // `0x3337CC`: the camera sits this far below its path point
  float farLimit = 0;                           // `0x33341C`: a strip with a vertex deeper than this is not drawn (`0x259098`)
  float routeFarLimit = 0;                      // `0x333418`: a route vertex deeper than this does not draw its triangle (`0x258D08`)
  std::vector<std::array<std::array<float, 3>, 16>> nameLetters;   // the name letters' places (entry 0x46E, `0x2B6088`): by `which`, each letter's x, y and scale
};

// What the card's request names (`view::MenuSceneKind::CourseCamera` words).
struct CourseCardCamera {
  std::uint32_t scene = 0;          // course + 7 * reverse
  std::uint32_t pointIndex = 0;     // the camera's point on the path
  std::int32_t direction = 1;       // 1 forwards, -1 reversed: the camera looks 0x52 points back along it
  std::int32_t nearCut = 0;         // the parts' near cut and fade as `0x259098` is passed them (the eased quarters divided by 4, `view::courseCardQuarters`)
  std::int32_t fade = 0;
  bool operator==(const CourseCardCamera&) const = default;
};

// The route's colours: the two words `0x258048` returns for 0x5F (the scale) and 0x5D (the base).
struct CourseCardRouteColours {
  std::uint32_t scale = 0, base = 0;
  bool operator==(const CourseCardRouteColours&) const = default;
};

struct CourseCardVertex2d {
  float x = 0, y = 0;       // on the 640 by 448 screen
  std::int32_t depth = 0;   // the chip's z (larger is nearer); for the route the z it sends (`depth >> 3`, 0 above 0x7E)
  std::uint32_t colour = 0; // red | green << 8 | blue << 16
  std::uint8_t alpha = 0;   // 0 to 0x80
  bool kick = true;         // false: the GS's ADC (the triangle ending at this corner is not drawn; the route's culls only)
};
// Triangle strips in one buffer (a view is some 12,000 strips a tick: one allocation each cost most of its build): strip i is `vertices[starts[i], starts[i + 1])`.
struct CourseCardStrips {
  std::vector<CourseCardVertex2d> vertices;
  std::vector<std::uint32_t> starts{0};
  std::size_t size() const { return starts.size() - 1; }
  bool empty() const { return size() == 0; }
  std::span<const CourseCardVertex2d> operator[](std::size_t i) const { return {vertices.data() + starts[i], vertices.data() + starts[i + 1]}; }
};

// The view's three lists, in the GS's order. `parts` go to the trail's buffer A, `base` to the screen, `route` to both buffer B and the screen.
struct CourseCardView {
  CourseCardStrips parts, base, route;
};

// The camera block `0x1DE0E10` (`0x27E0B8`): pitch, yaw, roll, a spare word, then the eye; none for a scene with no path.
std::array<float, 7> courseCardCameraBlock(const MenuCourseCardArt& art, const CourseCardCamera& camera);

// Why strips were left out (for the survey tool and tests): a parts or base strip with a vertex behind the camera, outside the chip's window, nearer than its cut or deeper than the far limit is left out whole,
// as `0x259098` does; a route corner is only counted in `routeAdc` (its triangle is not drawn).
struct CourseCardCulls {
  std::size_t kept = 0, behind = 0, window = 0, nearCut = 0, farLimit = 0, routeAdc = 0;
};

// The view `0x27E0B8` sends for `camera`.
CourseCardView courseCardView(const MenuCourseCardArt& art, const CourseCardCamera& camera, const CourseCardRouteColours& colours, CourseCardCulls* culls = nullptr);

// The last view made, given again while the art, the camera and the colours are the same: a tick builds the menus' layer at least twice (the anchors' build at 640 and the picture's at the output's width,
// `host::MenuLayers`), and the view does not depend on the width. Not thread-safe: one per owner of the builds.
class CourseCardViewMemo {
 public:
  const CourseCardView& view(const MenuCourseCardArt& art, const CourseCardCamera& camera, const CourseCardRouteColours& colours);

 private:
  const MenuCourseCardArt* art_ = nullptr;
  CourseCardCamera camera_;
  CourseCardRouteColours colours_;
  CourseCardView view_;
};

}  // namespace kamata::render::menu
