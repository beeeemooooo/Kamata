// The main menu's silhouette from the user's disc (`host::MenuFigure`): the set-up's numbers and the pose of W1's tick against the stock frame. Motion 2 at frame 49 is what the stock frame `t-1064`
// shows (W1 starts on motion 2; dump t-N shows frame N - 1015, the best of nine offsets by the figures' overlap, docs/status/k8/requests/r1e-silhouette-state.md). Its figure covers x 153 to 413 and y 31 to the
// bottom of the 597 x 448 frame, so x 164 to 443 of the 640-wide screen [measured]. What is protected: the colours and positions the set-up's table gives (motion 2's green (0, 134, 91)), the frame counts the
// kit is given, that the posed figure lands where the stock frame shows it (to 6 pixels), and that its triangles fit the figure pass's buffer. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <algorithm>
#include <cstdio>

#include "assets/game_files.h"
#include "check.h"
#include "disc_env.h"
#include "host/menu_figure.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/menu_figure_draw.h"
#include "render/menu/menu_figure.h"

int g_failures = 0;

using namespace kamata;

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("host_menu_figure_disc: skipped, no KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "%s\n", game.error.c_str());
    return 1;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) return 1;
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return 1;
  auto figure = host::MenuFigure::read(*game.value, image.value);
  if (!figure.ok()) {
    std::fprintf(stderr, "%s\n", figure.error.c_str());
    return 1;
  }
  host::MenuFigure& f = *figure.value;
  CHECK((f.frames() == std::array<std::uint32_t, 5>{401, 321, 321, 321, 301}));
  CHECK(f.motion(2).colour == (0u | 134u << 8 | 91u << 16) && f.motion(0).colour == (137u | 42u << 8 | 50u << 16) && f.motion(4).colour == (71u | 71u << 8 | 80u << 16));
  CHECK(f.motion(2).position.x == (-0.7f * 1.6f) * 1.6f && f.motion(2).position.z == (-1.0f * -1.6f) * -1.6f && f.motion(4).position.z == (-3.5f * -1.6f) * -1.6f);
  const render::menu::MenuFigureShape* shape = f.shape(2, 49, 49);
  CHECK(shape != nullptr);
  if (shape == nullptr) return 1;
  // The box of what shows: the triangles' corners and their edges' crossings of the screen's rows 0 and 448 (the legs go on below the screen).
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  const auto include = [&](float x, float y) { x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y); };
  const float rows = render::kLayer2dHeight;
  for (const std::array<float, 6>& t : shape->triangles) {
    for (int e = 0; e < 3; ++e) {
      const float ax = t[2 * e], ay = t[2 * e + 1], bx = t[2 * ((e + 1) % 3)], by = t[2 * ((e + 1) % 3) + 1];
      if (ay >= 0.0f && ay <= rows) include(ax, ay);
      for (const float edge : {0.0f, rows}) {
        if ((ay < edge) != (by < edge)) include(ax + (bx - ax) * (edge - ay) / (by - ay), edge);
      }
    }
  }
  const std::size_t triangles = shape->triangles.size();
  std::printf("host_menu_figure_disc: motion 2 frame 49: %zu triangles, box x %.1f to %.1f, y %.1f to %.1f\n", triangles, x0, x1, y0, y1);
  CHECK(x0 > 164.0f - 6.0f && x0 < 164.0f + 6.0f && x1 > 443.0f - 6.0f && x1 < 443.0f + 6.0f && y0 > 31.0f - 6.0f && y0 < 31.0f + 6.0f && y1 > 440.0f);
  CHECK(triangles > 1000 && triangles <= render::kMaxMenuFigureTriangles);   // the figure fits the figure pass's buffer
  CHECK(f.shape(2, 49, 59) == shape && f.shape(5, 0, 0) == nullptr && f.shape(2, 321, 0) == nullptr);   // the same camera row (10 rows a cycle) is the kept shape; no motion 5, no frame 321
  return g_failures == 0 ? 0 : 1;
}
