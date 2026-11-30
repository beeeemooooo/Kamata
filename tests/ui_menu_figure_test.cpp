// The main menu's figure poser (src/ui/cinematic/menu_figure.h) over a made-up one-bone figure: a rigid part of four vertices and two triangles seen by a camera 100 units in front of it with a lens of 100.
// What is protected: the projection is the cinematic's (lens times 0.8 across, times 0.368 down, the field's centre at screen column 320 and line 112, a line two rows), the character's position moves the
// whole figure, a triangle with a corner behind the camera is left out, and a frame that does not match the skeleton gives nothing.
#include <cmath>
#include <cstdio>

#include "check.h"
#include "ui/cinematic/menu_figure.h"

int g_failures = 0;

namespace {

using namespace kamata;

ui::FigureModel model() {
  ui::FigureModel m;
  m.skeleton.parent = {-1};
  m.skeleton.offsetFromTrack = {0};
  m.skeleton.restOffset = {{0.0f, 0.0f, 0.0f, 1.0f}};
  m.skeleton.restPosition = {{0.0f, 0.0f, 0.0f, 1.0f}};
  m.positionScale = 1.0f;
  m.rigidBone = 0;
  ui::FigurePart part;
  part.positions = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {0, 0, -150}};   // the last is behind the camera
  part.triangles = {{0, 1, 2}, {0, 1, 3}};
  m.parts.push_back(part);
  return m;
}

ui::FigureView look(float x) {
  ui::FigureView v;
  v.position = {x, 0.0f, 0.0f, 0.0f};
  v.camera.eye = {0.0f, 0.0f, -100.0f};
  v.camera.lens = 100.0f;
  v.camera.target = {0.0f, 0.0f, 0.0f};
  v.camera.reference = {0.0f, -1.6f, -100.0f};   // up = eye - reference: +y, as the pack's rows (the screen's y grows with the world's)
  v.xScale = 0.8f;
  v.yScale = 0.368f;
  return v;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

}  // namespace

int main() {
  const ui::FigureModel m = model();
  const std::array<std::int16_t, 3> angles[1] = {{0, 0, 0}};
  ui::CharacterFrame frame;
  frame.angles = angles;
  std::vector<ui::FigureTriangle> out;
  std::vector<core::Vec4> scratch;
  CHECK(ui::figureTriangles(m, frame, look(0.0f), out, scratch));
  CHECK(out.size() == 1);   // the second triangle has a corner behind the camera
  if (out.size() == 1) {
    CHECK(near(out[0].a[0], 320.0f) && near(out[0].a[1], 224.0f));                  // the axis lands on the screen's centre
    CHECK(near(out[0].b[0], 328.0f) && near(out[0].b[1], 224.0f));                  // 10 across at 100: 320 + 100 * 0.8 * 10 / 100
    CHECK(near(out[0].c[0], 320.0f) && near(out[0].c[1], 2.0f * (112.0f + 3.68f)));  // 10 down: a line is two rows
  }
  CHECK(ui::figureTriangles(m, frame, look(5.0f), out, scratch) && out.size() == 1 && near(out[0].a[0], 324.0f));   // the character's position moves it all
  ui::CharacterFrame wrong;   // no angles: not the skeleton's frame
  CHECK(!ui::figureTriangles(m, wrong, look(0.0f), out, scratch) && out.empty());
  if (g_failures != 0) std::printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
