#include "assets/geometry/course_texture_requests.h"

#include <algorithm>
#include <map>
#include <string>

namespace kamata::assets::geometry {
namespace {

class Collector {
 public:
  void add(const Material& m, const std::string& where) {
    if (!m.primitive.textured) return;
    if (m.texture == TextureKey{}) {  // the texture register was written as zero: no picture
      ++withoutPicture_;
      return;
    }
    if (m.sampling.maxMipLevel > 0 && !m.sampling.automaticMipBase && error_.empty()) error_ = where + ": a draw that mipmaps with level addresses of its own";
    std::uint8_t& levels = levels_[m.texture];
    levels = std::max(levels, m.sampling.maxMipLevel);
  }

  void pass(const PassGeometry& pass, const std::string& where) {
    for (std::size_t i = 0; i < pass.mesh.ranges.size(); ++i) add(pass.mesh.ranges[i].material, where + " range " + std::to_string(i));
    for (const BillboardBatch& batch : pass.billboards) add(batch.material, where + " billboards");
    for (const SpriteInstance& sprite : pass.sprites) add(sprite.material, where + " sprites");
  }

  void part(const CarPart& part, const std::string& where) {
    for (std::size_t i = 0; i < part.mesh.ranges.size(); ++i) add(part.mesh.ranges[i].draw.material, where + " range " + std::to_string(i));
  }

  core::Outcome<TextureRequests> take() {
    using Result = core::Outcome<TextureRequests>;
    if (!error_.empty()) return Result::failure("texture requests: " + error_);
    TextureRequests out;
    out.drawsWithoutPicture = withoutPicture_;
    for (const auto& [key, levels] : levels_) out.requests.push_back({key, levels});
    return Result::success(std::move(out));
  }

 private:
  std::map<TextureKey, std::uint8_t> levels_;
  std::size_t withoutPicture_ = 0;
  std::string error_;
};

}  // namespace

core::Outcome<TextureRequests> courseTextureRequests(const CourseGeometry& course) {
  Collector collector;
  for (std::size_t b = 0; b < course.blocks.size(); ++b) {
    for (std::size_t p = 0; p < course.blocks[b].passes.size(); ++p) collector.pass(course.blocks[b].passes[p], "block " + std::to_string(b) + " pass " + std::to_string(p));
  }
  for (std::size_t s = 0; s < course.sky.size(); ++s) collector.pass(course.sky[s], "sky record " + std::to_string(s));
  return collector.take();
}

core::Outcome<TextureRequests> coursePropsTextureRequests(const CourseProps& props) {
  Collector collector;
  for (std::size_t i = 0; i < props.parts.size(); ++i) collector.part(props.parts[i], "props part " + std::to_string(i));
  return collector.take();
}

core::Outcome<std::vector<TextureRequest>> raceTextureRequests(const CourseGeometry& course, const CourseProps& props, const TextureKey& redraw) {
  using Result = core::Outcome<std::vector<TextureRequest>>;
  const auto courseRequests = courseTextureRequests(course);
  if (!courseRequests.ok()) return Result::failure("the course's texture requests: " + courseRequests.error);
  const auto propsRequests = coursePropsTextureRequests(props);
  if (!propsRequests.ok()) return Result::failure("the props' texture requests: " + propsRequests.error);
  std::vector<TextureRequest> requests = courseRequests.value.requests;
  requests.insert(requests.end(), propsRequests.value.requests.begin(), propsRequests.value.requests.end());
  requests.push_back({redraw, 0});
  return Result::success(std::move(requests));
}

}  // namespace kamata::assets::geometry
