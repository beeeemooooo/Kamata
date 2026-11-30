// The course card's 3D view over made-up scenes (src/render/menu/course_card_view.h) and the menus' camera (menu_camera.h) against the game's own blocks: the world-to-screen matrix the camera and projection
// make from the oracle's blocks at k8-u6-c2 tick 3720 equals the game's `0x1DE0D20` of that tick; the camera block is placed on the path and looks back along it; a strip in front of the camera is kept with the
// depth's alpha, and a strip with one vertex behind it or nearer than its cut is dropped whole.
#include <cmath>
#include <cstdio>

#include "render/menu/course_card_view.h"
#include "render/menu/menu_camera.h"

using namespace kamata::render::menu;

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

namespace {

bool near(float a, float b, float relative) { return std::fabs(a - b) <= relative * std::fabs(b) + 1e-6f; }

// k8-u6-c2 tick 3720 (the course card, Park Town): the blocks `0x1DE0CB0`, `0x1DE0E10` and the matrix `0x1DE0D20` as the trace holds them (printed to four digits, so compared to 1 %).
void testMatrixAgainstTheGame() {
  const std::array<float, 9> p = {512.0f, 1.0f, 0.46f, 2048.0f, 2048.0f, 1.0f, 1.678e7f, 0.01f, 65536.0f};
  const std::array<float, 7> c = {-0.7664f, -1.322f, 0.0f, 0.0f, -124.5f, -3115.0f, -8797.0f};
  const float want[16] = {-2.543f, -2.483f, 0.002126f, -0.001363f, 2.773f, 3.105f, -0.002113f, 0.001354f, 1.686f, 0.6381f, -0.0005465f, 0.0003503f, 2.327e4f, 1.508e4f, 316.5f, 7.187f};
  const Matrix total = multiply(camera(c), projection(p, false));
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) CHECK(near(total.m[i][j], want[i * 4 + j], 0.015f));
}

MenuCourseCardArt artWithPath() {
  MenuCourseCardArt art;
  art.projection = {512.0f, 1.0f, 0.46f, 2048.0f, 2048.0f, 1.0f, 1.678e7f, 0.01f, 65536.0f};
  art.eyeDrop = 10.0f;
  art.farLimit = 507.0f;
  art.scenes.resize(1);
  MenuCourseCardSceneArt& s = art.scenes[0];
  for (int i = 0; i < 100; ++i) s.path.push_back({0.0f, 0.0f, static_cast<float>(i)});   // a straight path along +z, one unit a point
  s.pointsPerRow = 100;
  s.rows.push_back({});
  return art;
}

// The eye is the point lowered by the drop (y less 10), scaled by 16; the camera looks 0x52 points back along its direction: forwards at point 90 it looks towards point 8 (-z), so the yaw is pi.
void testCameraBlock() {
  const MenuCourseCardArt art = artWithPath();
  const std::array<float, 7> b = courseCardCameraBlock(art, {0, 90, 1});
  CHECK(b[4] == 0.0f && b[5] == -160.0f && b[6] == 1440.0f);
  CHECK(near(std::fabs(b[1]), 3.14159f, 0.001f));
  CHECK(b[2] == 0.0f);
  const std::array<float, 7> r = courseCardCameraBlock(art, {0, 10, -1});   // reversed: towards point 92 (+z), yaw 0
  CHECK(std::fabs(r[1]) < 1e-4f);
  CHECK(courseCardCameraBlock(art, {1, 0, 1})[4] == 0.0f);   // a scene past the list: no camera
}

// A base strip of three vertices well in front of the camera (reversed at point 10: the camera at z 160 looking down +z) is kept with an alpha from its depth; the same strip with a vertex behind the
// camera is dropped whole.
void testStrips() {
  MenuCourseCardArt art = artWithPath();
  MenuCourseCardSceneArt& s = art.scenes[0];
  s.vertices = {{{0.0f, -160.0f, 2000.0f}, 0x0000FFu}, {{50.0f, -160.0f, 2000.0f}, 0x0000FFu}, {{0.0f, -110.0f, 2000.0f}, 0x0000FFu},
                {{0.0f, -160.0f, 2000.0f}, 0x00FF00u}, {{50.0f, -160.0f, 2000.0f}, 0x00FF00u}, {{0.0f, -160.0f, 0.0f}, 0x00FF00u}};
  s.stripStarts = {0, 3, 6};
  s.base = {{0, 1}, {1, 2}, {2, 2}};
  CourseCardCulls culls;
  const CourseCardStrips strips = courseCardView(art, {0, 10, -1}, {}, &culls).base;
  CHECK(strips.size() == 1 && culls.kept == 1 && culls.behind == 1 && strips.vertices.size() == 3);   // the strip left out is taken back from the buffer
  if (strips.size() == 1) {
    const auto k = strips[0];
    CHECK(k.size() == 3 && k[0].colour == 0x0000FFu && k[0].kick);
    CHECK(k[0].depth > 0 && k[0].alpha > 0 && k[0].alpha <= 0x80);
    CHECK(near(k[0].x, 320.0f, 0.01f));   // straight ahead: the screen's centre
  }
}

// The GS's order (docs/status/k8/u6-course-card-trail.md 1.1): the base parts 2, 1, 0 and the flagged parts from the highest down, each part's strips in the file's order; the parts take the camera's eased cut.
void testOrder() {
  MenuCourseCardArt art = artWithPath();
  MenuCourseCardSceneArt& s = art.scenes[0];
  // Six one-strip parts, each a triangle in front of the camera told apart by its colour (the part's number).
  for (std::uint32_t p = 0; p < 6; ++p) {
    for (int k = 0; k < 3; ++k) s.vertices.push_back({{static_cast<float>(10 * k), -160.0f + static_cast<float>(10 * (k == 2)), 2000.0f}, p});
    s.stripStarts.push_back(3 * p);
  }
  s.stripStarts.push_back(18);
  s.base = {{0, 1}, {1, 2}, {2, 3}};
  s.parts = {{3, 4}, {4, 5}, {5, 6}};
  s.rows[0][2 + 0] = 1, s.rows[0][2 + 2] = 1;   // parts 0 and 2 flagged
  const CourseCardView view = courseCardView(art, {0, 10, -1}, {});
  CHECK(view.base.size() == 3 && view.base[0][0].colour == 2 && view.base[2][0].colour == 0);
  CHECK(view.parts.size() == 2 && view.parts[0][0].colour == 5 && view.parts[1][0].colour == 3);
  // A near cut deeper than the strips (the chip's z grows nearer) drops the parts, never the base (cut 0).
  CourseCardCamera cut{0, 10, -1};
  cut.nearCut = 100000;
  const CourseCardView culled = courseCardView(art, cut, {});
  CHECK(culled.parts.empty() && culled.base.size() == 3);
}

// The route (`0x258D08`): every corner is sent, one past the far limit gets ADC (its triangle alone is not drawn); the colour is `(z * scale >> 8) + base` per channel with z = depth >> 3 (0 above 0x7E),
// the alpha 0x40, the z sent that z.
void testRoute() {
  MenuCourseCardArt art = artWithPath();
  MenuCourseCardSceneArt& s = art.scenes[0];
  s.routeVertices = {{0, -160, 2000}, {50, -160, 2000}, {0, -110, 2000}, {50, -110, 2000}};
  s.routeStripStarts = {0, 4};
  art.routeFarLimit = 1e9f;
  const CourseCardRouteColours colours{0x00804020u, 0x00010203u};
  CourseCardCulls culls;
  const CourseCardView view = courseCardView(art, {0, 10, -1}, colours, &culls);
  CHECK(view.route.size() == 1 && culls.routeAdc == 0);
  if (view.route.size() == 1) {
    const CourseCardVertex2d& v = view.route[0][0];
    const std::int32_t z = v.depth;
    CHECK(v.alpha == 0x40 && v.kick && z >= 0 && z <= 0x7E);
    const std::uint32_t r = (static_cast<std::uint32_t>(z) * 0x20 >> 8) + 0x03, g = (static_cast<std::uint32_t>(z) * 0x40 >> 8) + 0x02, b = (static_cast<std::uint32_t>(z) * 0x80 >> 8) + 0x01;
    CHECK(v.colour == ((r & 0xFF) | (g & 0xFF) << 8 | (b & 0xFF) << 16));
  }
  art.routeFarLimit = -1.0f;   // every corner beyond it: all get ADC, the strip is still sent
  CourseCardCulls all;
  const CourseCardView far = courseCardView(art, {0, 10, -1}, colours, &all);
  CHECK(far.route.size() == 1 && all.routeAdc == 4 && !far.route[0][3].kick);
}

// The memo gives the same view back while the art, the camera and the colours are the same, and makes it again (as `courseCardView` does) when one of them changes.
void testMemo() {
  MenuCourseCardArt art = artWithPath();
  MenuCourseCardSceneArt& s = art.scenes[0];
  s.routeVertices = {{0, -160, 2000}, {50, -160, 2000}, {0, -110, 2000}, {50, -110, 2000}};
  s.routeStripStarts = {0, 4};
  art.routeFarLimit = 1e9f;
  CourseCardRouteColours colours{0x00804020u, 0x00010203u};
  const CourseCardCamera camera{0, 10, -1};
  CourseCardViewMemo memo;
  const CourseCardView& first = memo.view(art, camera, colours);
  const std::uint32_t firstColour = first.route.empty() ? 0 : first.route[0][0].colour;
  CHECK(&memo.view(art, camera, colours) == &first && first.route.size() == 1);
  colours.base = 0x00101010u;
  const CourseCardView& again = memo.view(art, camera, colours);
  const CourseCardView fresh = courseCardView(art, camera, colours);
  CHECK(again.route.size() == 1 && fresh.route.size() == 1 && again.route[0][0].colour == fresh.route[0][0].colour && again.route[0][0].colour != firstColour);
  CourseCardCamera moved = camera;
  moved.pointIndex = 11;
  const CourseCardView& next = memo.view(art, moved, colours);
  const CourseCardView freshMoved = courseCardView(art, moved, colours);
  CHECK(next.route.vertices.size() == freshMoved.route.vertices.size() && (next.route.empty() || next.route[0][0].x == freshMoved.route[0][0].x));
}

}  // namespace

int main() {
  testMatrixAgainstTheGame();
  testCameraBlock();
  testStrips();
  testOrder();
  testRoute();
  testMemo();
  if (g_failures == 0) std::printf("course card view: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
