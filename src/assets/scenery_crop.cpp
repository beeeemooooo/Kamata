#include "assets/scenery_crop.h"

#include <algorithm>

#include "assets/texture/course_textures.h"
#include "assets/texture/texture_rect.h"

namespace kamata::assets {

namespace geo = geometry;

core::Outcome<TextureRectangle> sampledRectangle(std::span<const geo::TextureUse> uses) {
  using Result = core::Outcome<TextureRectangle>;
  if (uses.empty()) return Result::failure("no texture to cut");
  TextureRectangle box{~0u, ~0u, 0, 0};
  for (const geo::TextureUse& use : uses) {
    if (use.extraLevels != 0) return Result::failure("a texture with mip levels");
    if (use.width != uses[0].width || use.height != uses[0].height) return Result::failure("keys of different sizes");
    for (std::uint32_t y = 0; y < use.height; ++y) {
      for (std::uint32_t x = 0; x < use.width; ++x) {
        if (!use.samples(x, y)) continue;
        box.x0 = std::min(box.x0, x);
        box.y0 = std::min(box.y0, y);
        box.x1 = std::max(box.x1, x + 1);
        box.y1 = std::max(box.y1, y + 1);
      }
    }
  }
  if (box.x1 == 0) return Result::failure("textured ranges that sample no texel");
  box.x0 -= std::min(box.x0, kFilterMargin);
  box.y0 -= std::min(box.y0, kFilterMargin);
  box.x1 = std::min(uses[0].width, box.x1 + kFilterMargin);
  box.y1 = std::min(uses[0].height, box.y1 + kFilterMargin);
  return Result::success(box);
}

RenderTexture croppedPicture(const CpuTexture& texture, const TextureRectangle& box) {
  CpuTexture cut;
  cut.width = box.width();
  cut.height = box.height();
  cut.indexed = true;
  cut.palette = texture.palette;
  cut.indices.reserve(std::size_t{cut.width} * cut.height);
  for (std::uint32_t y = box.y0; y < box.y1; ++y) {
    const auto row = texture.indices.begin() + static_cast<std::ptrdiff_t>(std::size_t{y} * texture.width + box.x0);
    cut.indices.insert(cut.indices.end(), row, row + cut.width);
  }
  return expandTexture(CourseTexture{{std::move(cut)}});
}

void moveTextureCoordinates(std::span<geo::CarPart> parts, std::uint32_t width, std::uint32_t height, const TextureRectangle& box) {
  for (geo::CarPart& part : parts) {
    for (geo::CarVertex& vertex : part.mesh.vertices) {
      vertex.uv[0] = (vertex.uv[0] * static_cast<float>(width) - static_cast<float>(box.x0)) / static_cast<float>(box.width());
      vertex.uv[1] = (vertex.uv[1] * static_cast<float>(height) - static_cast<float>(box.y0)) / static_cast<float>(box.height());
    }
  }
}

}  // namespace kamata::assets
