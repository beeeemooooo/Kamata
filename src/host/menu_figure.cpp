#include "host/menu_figure.h"

#include <span>
#include <string>
#include <utility>

#include "assets/menu/menu_figure.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {
namespace {

constexpr std::uint16_t kRigidBone = 3;   // `0x236998` writes 3 at each part's +0x78 (0x236A40), as the cinematic's set-up does

// The set-up's cases (`0x2360A0`: 0x236164 to 0x2362C4; the switch's cases 0x23664C to 0x2367AC hold the same values). x and z of work + 0x1990 are either one of the four floats at `0x3330DC`
// (`MenuSceneRelease::figureOffsets`: -0.6, 1.4, -0.7, 2.7) or an immediate of the case; y is 0 in every case. The colour's three words are immediates, halved by `(v + (v >> 31)) >> 1`
// (0x2362C8 to 0x236320) into the FOGCOL bytes the parts are drawn in.
struct MotionCase {
  int xFloat;      // index into the four floats, or -1: `x` is the immediate
  float x;
  int zFloat;
  float z;
  std::int32_t red, green, blue;   // before halving
};
constexpr MotionCase kCases[MenuFigure::kMotions] = {
    {0, 0.0f, -1, -1.5f, 0x112, 0x54, 0x64},
    {-1, -1.0f, 1, 0.0f, 0x72, 0x88, 0x132},
    {2, 0.0f, -1, -1.0f, 0, 0x10C, 0xB6},
    {-1, -1.0f, 3, 0.0f, 0xBA, 0x42, 0xD4},
    {-1, -0.5f, -1, -3.5f, 0x8E, 0x8E, 0xA0},
};

std::uint32_t halved(std::int32_t v) { return static_cast<std::uint32_t>((v + (v < 0 ? 1 : 0)) >> 1) & 0xFFu; }

ui::CinematicCameraRow rowOf(const assets::CinematicCameraRow& row) { return {row.eye, row.lens, row.target, row.reference}; }

// A part's strips cut into triangles of position indices (a strip of n records is n - 2 triangles over consecutive records, as the cinematic's draw does).
std::vector<std::array<std::uint16_t, 3>> trianglesOf(const assets::CharacterPart& part) {
  std::vector<std::array<std::uint16_t, 3>> out;
  for (const assets::CharacterStrip& strip : part.strips) {
    for (std::size_t i = 2; i < strip.records.size(); ++i) out.push_back({strip.records[i - 2].position, strip.records[i - 1].position, strip.records[i].position});
  }
  return out;
}

}  // namespace

core::Outcome<std::unique_ptr<MenuFigure>> MenuFigure::read(assets::GameFiles& game, const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::unique_ptr<MenuFigure>>;
  const assets::MenuSceneRelease& release = game.release().menu.scene;
  auto pack = game.archive().readUnpacked(release.figureEntry);
  if (!pack.ok()) return Result::failure("the figure's pack: " + pack.error);
  auto read = assets::readMenuFigure(pack.value);
  if (!read.ok()) return Result::failure(read.error);
  assets::MenuFigure& f = read.value;
  if (f.camera.rows.empty()) return Result::failure("the figure's camera track has no rows");

  std::unique_ptr<MenuFigure> out(new MenuFigure());
  assets::ImageReader reader(image);
  float floats[4];
  for (std::uint32_t i = 0; i < 4; ++i) floats[i] = reader.f32(release.figureOffsets + 4 * i);
  const float scaleYZ = reader.f32(release.figureScales), scaleX = reader.f32(release.figureScales + 4);
  out->xScale_ = reader.f32(release.figureProjection);
  out->yScale_ = reader.f32(release.figureProjection + 4);
  if (const core::Status words = reader.status(); !words.ok()) return Result::failure("the figure's set-up words: " + words.error);
  for (std::size_t m = 0; m < kMotions; ++m) {
    const MotionCase& c = kCases[m];
    const float x = c.xFloat < 0 ? c.x : floats[c.xFloat], z = c.zFloat < 0 ? c.z : floats[c.zFloat];
    // Scaled once before the first pose and once after (0x236324 to 0x23636C, 0x2363A0 to 0x2363CC): x by +1.6 twice, y and z by -1.6 twice.
    out->motions_[m].position = {(x * scaleX) * scaleX, (0.0f * scaleYZ) * scaleYZ, (z * scaleYZ) * scaleYZ, 0.0f};
    out->motions_[m].colour = halved(c.red) | halved(c.green) << 8 | halved(c.blue) << 16;
    out->frames_[m] = f.rotations[m].frames;
    out->angles_[m] = std::move(f.rotations[m].angles);
    out->offsets_[m] = std::move(f.translations[m].offsets);
  }
  out->bones_ = f.rotations[0].bones;
  out->entries_ = f.translations[0].entries;
  for (const assets::CinematicCameraRow& row : f.camera.rows) out->rows_.push_back(rowOf(row));

  ui::FigureModel& model = out->model_;
  model.skeleton.parent = f.hierarchy.parent;
  model.skeleton.offsetFromTrack = f.hierarchy.offsetFromTrack;
  for (const auto& o : f.restOffsets) model.skeleton.restOffset.push_back({o[0], o[1], o[2], o[3]});
  for (const auto& o : f.restPositions) model.skeleton.restPosition.push_back({o[0], o[1], o[2], o[3]});
  model.positionScale = f.partSetHeader.positionScale;
  model.rigidBone = kRigidBone;
  for (const assets::CharacterPart& part : f.parts) {
    ui::FigurePart p;
    p.positions = part.positions;
    for (const assets::CharacterSkinGroup& g : part.groups) p.groups.push_back({g.bones, g.vertexCount});
    p.weights = part.weights;
    p.triangles = trianglesOf(part);
    model.parts.push_back(std::move(p));
  }
  return Result::success(std::move(out));
}

const render::menu::MenuFigureShape* MenuFigure::shape(const view::MenuCallFrame& frame) {
  for (const view::MenuSceneRequest& request : frame.scenes) {
    if (request.kind != view::kindOf(view::MenuSceneKind::Silhouette)) continue;
    namespace word = view::silhouette_word;
    return shape(request.words[word::kMotion], request.words[word::kFrame], request.words[word::kTicks]);
  }
  return nullptr;
}

const render::menu::MenuFigureShape* MenuFigure::shape(std::uint32_t motion, std::uint32_t frame, std::uint32_t ticks) {
  if (motion >= kMotions || frame >= frames_[motion]) return nullptr;
  const Key key{motion, frame, static_cast<std::uint32_t>(ticks % rows_.size())};   // `0x22CC50`: one row a tick, back to the first after the last
  if (shown_ == key) return &shape_;
  ui::CharacterFrame pose;
  pose.angles = std::span<const std::array<std::int16_t, 3>>(angles_[motion]).subspan(std::size_t{frame} * bones_, bones_);
  pose.offsets = std::span<const std::array<float, 4>>(offsets_[motion]).subspan(std::size_t{frame} * entries_, entries_);
  const ui::FigureView look{motions_[motion].position, rows_[key.row], xScale_, yScale_};
  shown_.reset();
  if (!ui::figureTriangles(model_, pose, look, triangles_, scratch_)) return nullptr;
  shape_.triangles.clear();
  for (const ui::FigureTriangle& t : triangles_) shape_.triangles.push_back({t.a[0], t.a[1], t.b[0], t.b[1], t.c[0], t.c[1]});
  shape_.colour = motions_[motion].colour;
  shown_ = key;
  return &shape_;
}

}  // namespace kamata::host
