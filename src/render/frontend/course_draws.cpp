#include <iterator>
#include <string>

#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/window_reflection.h"
#include "render/frontend/pass_behaviour.h"

namespace kamata::render::detail {

namespace {

constexpr core::Vec4 kWhite = {1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::uint32_t kIdentity = 0;  // the stream's first transform

}  // namespace

// The game draws pass 0 of every listed block and then pass 1 of every one, each from the farthest block to the nearest (docs/behaviour/course-draw-passes.md 3.1). The facts list the blocks nearest
// first, so each pass walks the list backwards. Every surface is drawn once, with the state of its material (a translucent one under the game's alpha test and blend, `convertCourseMaterial`).
core::Status addCourseDraws(CommandStream& stream, const Scene& scene, const view::CourseFacts& course, const view::PropFacts& props) {
  for (std::uint16_t i = 0; i < course.blockCount; ++i) {
    const std::uint16_t block = course.blocks[i].block;
    if (block >= scene.courseBlocks.size()) {
      return core::failed("the course's block list names block " + std::to_string(block) + ", and the scene has " + std::to_string(scene.courseBlocks.size()));
    }
  }
  constexpr PassKind kPasses[] = {PassKind::Course0, PassKind::Course1};
  for (std::size_t p = 0; p < std::size(kPasses); ++p) {
    for (std::uint16_t i = course.blockCount; i > 0; --i) {
      const MeshDraws& draws = scene.courseBlocks[course.blocks[i - 1].block][p];
      for (const MeshItem& item : draws.items) {
        // A window's redraw: its picture slides with where the camera is (the shift is one pair for the batch).
        const GlassShift shift = item.glass ? glassShift(stream.frame.cameraPosition, item.glassPoint) : GlassShift{};
        appendDraw(stream, kPasses[p], draws, animatedItem(scene, props, item), kIdentity, kWhite, 0, shift.s, shift.t);
      }
    }
  }
  return core::done();
}

// The game sends the sky's records in this order (docs/behaviour/course-draw-passes.md 1.1): the record at +0x10 (the gradient), then +0x00 (the clouds), then +0x20 (a small grey piece). The
// blend each is sent under is its materials' (`convertSkyMaterial`). A course with fewer records draws the ones it has.
void addSkyDraws(CommandStream& stream, const Scene& scene, const view::PropFacts& props) {
  constexpr std::size_t kOrder[] = {1, 0, 2};
  static_assert(std::size(kOrder) == behaviour::kSkyRecordCount);
  for (const std::size_t index : kOrder) {
    if (index >= scene.sky.size()) continue;
    const MeshDraws& record = scene.sky[index];
    for (const MeshItem& item : record.items) appendDraw(stream, PassKind::Sky, record, animatedItem(scene, props, item), kIdentity, kWhite);
  }
}

}  // namespace kamata::render::detail
