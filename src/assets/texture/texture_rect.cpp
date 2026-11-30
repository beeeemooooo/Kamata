#include "assets/texture/texture_rect.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "assets/texture/cpu_texture.h"

namespace kamata::assets {

namespace {

// The words one level holds (its indices or its colours): its width times its height, or the level is malformed.
bool levelWhole(const CpuTexture& level) {
  const std::size_t texels = std::size_t{level.width} * level.height;
  return (level.indexed ? level.indices.size() : level.colours.size()) == texels;
}

// The one expansion: the rectangle (`x`, `y`, `width`, `height`, inside the level: the callers check it) of `level`, row after row, through `expandGameColour`.
std::vector<std::uint32_t> expandLevelRect(const CpuTexture& level, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) {
  std::vector<std::uint32_t> rgba(std::size_t{width} * height);
  for (std::uint32_t row = 0; row < height; ++row) {
    const std::size_t from = std::size_t{y + row} * level.width + x;
    std::uint32_t* const to = rgba.data() + std::size_t{row} * width;
    if (level.indexed) {
      for (std::uint32_t c = 0; c < width; ++c) to[c] = expandGameColour(level.palette[level.indices[from + c]]);
    } else {
      for (std::uint32_t c = 0; c < width; ++c) to[c] = expandGameColour(level.colours[from + c]);
    }
  }
  return rgba;
}

}  // namespace

RenderTexture expandTexture(const CourseTexture& texture) {
  RenderTexture out;
  if (texture.levels.empty()) return out;
  out.width = texture.levels[0].width;
  out.height = texture.levels[0].height;
  for (const CpuTexture& level : texture.levels) {
    // (a malformed level, words short of its size, expands to the words it has, as before: `toColours`)
    if (!levelWhole(level)) {
      const std::vector<std::uint32_t> words = toColours(level);
      std::vector<std::uint32_t> rgba(words.size());
      std::transform(words.begin(), words.end(), rgba.begin(), expandGameColour);
      out.levels.push_back(std::move(rgba));
      continue;
    }
    out.levels.push_back(expandLevelRect(level, 0, 0, level.width, level.height));
  }
  return out;
}

// The refusals of a rectangle of `texture` (the one place they are made: `expandTextureRect` and `expandVariantRect` both go through it): no levels or more than 16, an empty rectangle, a corner off the last level's
// texels, a level short of its words, a rectangle leaving a level.
static core::Status checkedRect(const CourseTexture& texture, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) {
  const auto rect = [&] { return std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(width) + " x " + std::to_string(height); };
  if (texture.levels.empty() || texture.levels.size() > 16) return core::failed("a texture of " + std::to_string(texture.levels.size()) + " levels has no rectangle to expand");
  if (width == 0 || height == 0) return core::failed("the rectangle " + rect() + " is empty");
  const std::uint32_t align = 1u << (texture.levels.size() - 1);
  if (x % align != 0 || y % align != 0) return core::failed("the rectangle " + rect() + " has a corner off the last level's texels (" + std::to_string(align) + ")");
  for (std::size_t l = 0; l < texture.levels.size(); ++l) {
    const CpuTexture& level = texture.levels[l];
    const std::uint32_t lx = x >> l, ly = y >> l;
    const std::uint32_t lw = std::max(1u, width >> l), lh = std::max(1u, height >> l);
    if (!levelWhole(level)) return core::failed("level " + std::to_string(l) + " holds fewer words than its " + std::to_string(level.width) + " x " + std::to_string(level.height));
    if (std::uint64_t{lx} + lw > level.width || std::uint64_t{ly} + lh > level.height) {
      return core::failed("the rectangle " + rect() + " leaves level " + std::to_string(l) + " (" + std::to_string(level.width) + " x " + std::to_string(level.height) + ")");
    }
  }
  return core::done();
}

core::Outcome<RenderTexture> expandTextureRect(const CourseTexture& texture, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height) {
  using Result = core::Outcome<RenderTexture>;
  if (const core::Status checked = checkedRect(texture, x, y, width, height); !checked.ok()) return Result::failure(checked.error);
  RenderTexture out;
  out.width = width;
  out.height = height;
  for (std::size_t l = 0; l < texture.levels.size(); ++l) out.levels.push_back(expandLevelRect(texture.levels[l], x >> l, y >> l, std::max(1u, width >> l), std::max(1u, height >> l)));
  return Result::success(std::move(out));
}

core::Outcome<RenderTexture> expandVariantRect(const CourseTexture& base, const PagePatch* patch, const std::array<std::uint32_t, 16>* palette, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                                               std::uint32_t height) {
  using Result = core::Outcome<RenderTexture>;
  if (const core::Status checked = checkedRect(base, x, y, width, height); !checked.ok()) return Result::failure(checked.error);   // (the refusals are the plain rectangle's)
  if (patch == nullptr && palette == nullptr) return expandTextureRect(base, x, y, width, height);
  // The rectangle's indices of each level, the chain's colours and runs put over them, as a texture of the rectangle's own size that the checked expansion then takes whole.
  CourseTexture window;
  for (std::size_t l = 0; l < base.levels.size(); ++l) {
    const CpuTexture& from = base.levels[l];
    if (!from.indexed) return Result::failure("level " + std::to_string(l) + " is not indexed: the animated props' variants are of indexed textures");
    CpuTexture cut;
    cut.width = std::max(1u, width >> l);
    cut.height = std::max(1u, height >> l);
    cut.indexed = true;
    cut.palette = from.palette;
    if (palette != nullptr) std::copy(palette->begin(), palette->end(), cut.palette.begin());
    cut.indices.resize(std::size_t{cut.width} * cut.height);
    const std::uint32_t lx = x >> l, ly = y >> l;
    for (std::uint32_t row = 0; row < cut.height; ++row) {
      const std::uint8_t* src = from.indices.data() + std::size_t{ly + row} * from.width + lx;
      std::copy(src, src + cut.width, cut.indices.data() + std::size_t{row} * cut.width);
    }
    window.levels.push_back(std::move(cut));
  }
  if (patch != nullptr) {
    forEachRunTexelIn(base, *patch, x, y, width, height, [&](std::uint32_t level, std::uint32_t column, std::uint32_t row, std::uint8_t index) {
      CpuTexture& cut = window.levels[level];
      cut.indices[std::size_t{row} * cut.width + column] = index;
      return true;
    });
  }
  return expandTextureRect(window, 0, 0, width, height);
}

}  // namespace kamata::assets
