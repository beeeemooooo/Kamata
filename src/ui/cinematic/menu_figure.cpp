#include "ui/cinematic/menu_figure.h"

#include "ui/cinematic/cinematic_camera.h"

namespace kamata::ui {
namespace {

// The chip's screen centre (the projection's 2048, `0x22CB88`) less the menus' field offset (`XYOFFSET_2` 0x6C00, 0x7900 in sixteenths): the point the view's axis lands on, in screen columns and field lines.
constexpr float kCentreColumn = 2048.0f - 1728.0f, kCentreLine = 2048.0f - 1936.0f;
constexpr float kRowsPerLine = 2.0f;   // a field line is two of the 448 rows
constexpr float kNearestDepth = 1.0f;  // the projection's near plane [ours: a corner nearer than it is not projected]

}  // namespace

bool figureTriangles(const FigureModel& model, const CharacterFrame& frame, const FigureView& look, std::vector<FigureTriangle>& out, std::vector<core::Vec4>& scratch) {
  out.clear();
  const std::vector<core::Mat4> skin = evaluateBones(model.skeleton, frame, characterPlacement(look.position));
  if (skin.empty()) return false;
  const view::CameraFacts camera = cinematicCameraFacts(look.camera, CinematicConstants{.projectionXScale = look.xScale, .projectionYScale = look.yScale});
  const core::Vec4 eye = camera.pose.row[3];
  const float across = look.camera.lens * look.xScale, down = look.camera.lens * look.yScale;
  struct Corner {
    float x = 0, y = 0;
    bool shown = false;
  };
  std::vector<Corner> corners;
  for (const FigurePart& part : model.parts) {
    PartVertices vertices;
    vertices.positions = part.positions;
    vertices.positionScale = model.positionScale;
    vertices.groups = part.groups;
    vertices.weights = part.weights;
    vertices.rigidBone = model.rigidBone;
    skinPositions(vertices, skin, scratch);
    corners.assign(scratch.size(), Corner{});
    for (std::size_t v = 0; v < scratch.size(); ++v) {
      const core::Vec4 relative = core::subtract(normalizeByW(scratch[v]), eye);
      const float x = core::innerProduct(relative, camera.pose.row[0]), y = core::innerProduct(relative, camera.pose.row[1]), z = core::innerProduct(relative, camera.pose.row[2]);
      if (!(z >= kNearestDepth)) continue;
      corners[v] = {kCentreColumn + across * x / z, kRowsPerLine * (kCentreLine + down * y / z), true};
    }
    for (const std::array<std::uint16_t, 3>& t : part.triangles) {
      if (t[0] >= corners.size() || t[1] >= corners.size() || t[2] >= corners.size()) continue;
      const Corner &a = corners[t[0]], &b = corners[t[1]], &c = corners[t[2]];
      if (!a.shown || !b.shown || !c.shown) continue;
      out.push_back({{a.x, a.y}, {b.x, b.y}, {c.x, c.y}});
    }
  }
  return true;
}

}  // namespace kamata::ui
