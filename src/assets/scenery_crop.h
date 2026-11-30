#pragma once
// The cut of a scenery type's textures (docs/behaviour/scenery-objects.md 2.3, D528): every key of a type names the whole 512 x 1024 atlas, and only a small rectangle of it is sampled, so the type's pictures are
// kept as that rectangle (one texel more on each side for the filter) and its parts' texture coordinates are moved into it. Pure arithmetic on made data, load-time and stateless (D55).
#include <cstdint>
#include <span>
#include <vector>

#include "assets/geometry/course_texture_coverage.h"
#include "assets/geometry/mesh.h"
#include "assets/render_assets.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kFilterMargin = 1;   // texels kept round the sampled rectangle, for the bilinear filter

// A rectangle of texels (x0, y0, x1, y1; the end exclusive).
struct TextureRectangle {
  std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  std::uint32_t width() const { return x1 - x0; }
  std::uint32_t height() const { return y1 - y0; }
};

// The rectangle some range of the type's parts samples in any of its keys, widened by the filter's margin and kept within the keys' common size. Fails (without a type's name: the caller adds it) for a key with
// mip levels, keys of different sizes, and no texel sampled at all.
core::Outcome<TextureRectangle> sampledRectangle(std::span<const geometry::TextureUse> uses);

// The rectangle of `texture` (indexed) as a one-level colour picture.
RenderTexture croppedPicture(const CpuTexture& texture, const TextureRectangle& box);

// The parts' texture coordinates, over the whole key (`width` x `height` texels), as they are over the picture cut to `box`: `(u width - x0) / box.width`, and the same for v.
void moveTextureCoordinates(std::span<geometry::CarPart> parts, std::uint32_t width, std::uint32_t height, const TextureRectangle& box);

}  // namespace kamata::assets
