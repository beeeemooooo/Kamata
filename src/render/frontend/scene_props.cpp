#include <string>

#include "core/rotation.h"
#include "render/frontend/detail/part_meshes.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/prop_parts.h"

namespace kamata::render::detail {

namespace {

namespace geo = assets::geometry;

// The scene's texture of each range of a prop part: the course's own, found by the key the range names (the props' pictures are uploaded with the course's), none for an untextured range. A textured range whose
// texture register was written as zero (the key `TextureKey{}`) has no picture: the assets layer reads none for it (`coursePropsTextureRequests` counts it as a draw without a picture: 3 on the disc, parts 0, 1
// and 4 of course 14's props, group 6: the start gantry's lamps, which group 6's placements never draw, its kinds being 5, 6, 7, 0xC and 0x14) and it is drawn with its vertex colours alone (ours: the game samples
// whatever the GS holds at block 0). Playtest 3: until then course 14 could not be loaded at all (the Grand Prix's class 4, the attract's group 6 demo).
core::Outcome<std::vector<TextureId>> resolveTextures(const geo::CarPart& part, const TextureTable& textures, std::size_t number) {
  using Result = core::Outcome<std::vector<TextureId>>;
  std::vector<TextureId> out;
  for (const geo::CarRange& range : part.mesh.ranges) {
    if (!range.draw.material.primitive.textured || range.draw.material.texture == geo::TextureKey{}) {
      out.push_back(kNoTexture);
      continue;
    }
    const auto id = findTexture(textures.keys, range.draw.material.texture);
    if (!id.ok()) return Result::failure("prop part " + std::to_string(number) + ": " + id.error);
    out.push_back(id.value);
  }
  return Result::success(std::move(out));
}

}  // namespace

core::Status addProps(SceneBuilder& builder, const assets::RenderCourse& course, const TextureTable& textures) {
  SceneProps& props = builder.scene().props;
  const std::vector<geo::CarPart>& parts = course.props.parts;
  for (const assets::PropPlacement& placement : course.propPlacements) {
    if (!isPlacementKind(placement.kind)) return core::failed("a prop placement of kind " + std::to_string(placement.kind) + ", which the game's draw handles as the part it drew last (docs/behaviour/course-draw-passes.md 9.1)");
  }
  if (!course.propPlacements.empty() && parts.size() <= kLastPropPart) {
    return core::failed("the props file has " + std::to_string(parts.size()) + " parts, and a lamp, a board or a sign can name part " + std::to_string(kLastPropPart));
  }
  for (std::size_t number = 0; number < parts.size(); ++number) {
    const auto pictures = resolveTextures(parts[number], textures, number);
    if (!pictures.ok()) return core::failed(pictures.error);
    auto drawn = partDraws(builder, addPartMesh(builder, parts[number]), parts[number], pictures.value, ModelPass::Ordinary);
    if (!drawn.ok()) return core::failed("props part " + std::to_string(number) + ": " + drawn.error);
    props.parts.push_back(std::move(drawn.value));
  }
  for (const assets::PropPlacement& placement : course.propPlacements) {
    core::Mat4 pose = core::turnedAboutY(placement.yaw);
    pose.row[3] = {placement.position[0], placement.position[1], placement.position[2], 1.0f};
    props.places.push_back({placement.kind, pose});
  }
  return core::done();
}

}  // namespace kamata::render::detail
