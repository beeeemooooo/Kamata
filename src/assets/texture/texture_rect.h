#pragma once
// A course texture expanded to colour, whole or only inside a rectangle (docs/status/k8/memory.md P1): the renderer keeps a course's textures indexed until it knows the rectangle its draws
// sample (`render::planTextureCrops`), then expands that rectangle alone. Most of a course's keys are a page of texels named under another palette and sampled in a small corner of it, so
// expanding each whole was most of a race's load and memory. One expansion of a level's texels serves both (`expandTexture`, `expandTextureRect`).
#include <algorithm>
#include <cstdint>

#include "assets/render_assets.h"
#include "assets/texture/course_texture_table.h"
#include "assets/texture/course_texture_variants.h"
#include "core/outcome.h"

namespace kamata::assets {

// Every level of `texture` through `expandGameColour`, each at its own size.
RenderTexture expandTexture(const CourseTexture& texture);

// The rectangle (`x`, `y`, `width`, `height` in the first level's texels) of every level, each level's at the rectangle shifted right by the level (level l: x >> l, y >> l, at least one
// texel wide and high), through `expandGameColour`; the result's `width` and `height` are the rectangle's. Refused (nothing read) unless the corner is a multiple of 2^(levels - 1) (so that
// every level's rectangle is whole texels of that level: the caller's rule, `render::planTextureCrops`), the rectangle is not empty, and every level's rectangle is inside that level.
core::Outcome<RenderTexture> expandTextureRect(const CourseTexture& texture, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height);

// The same rectangle of `base` with the animated props' change put over it: a chain's runs in the page (`patch`) and its 16 palette colours (`palette`), either null for none (both null: `expandTextureRect`).
// The result equals `expandTextureRect` of the texture the chain made. A run at a level the base lacks is skipped: the course's mip chain is the base's, and a chain can only have written the levels its
// page was read with (`CourseTextureVariants::Page::extraLevels` is the most any request asks for).
core::Outcome<RenderTexture> expandVariantRect(const CourseTexture& base, const PagePatch* patch, const std::array<std::uint32_t, 16>* palette, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                                               std::uint32_t height);

// The one walk of a chain's runs over a rectangle (`x`, `y`, `width`, `height` in the first level's texels) of `base`: for each texel of a run that falls inside its level's rectangle (level l: x >> l, y >> l, at least one
// texel wide and high), `visit(level, column, row, index)` with the column and row relative to that rectangle. A run at a level the base lacks is skipped (see `expandVariantRect`). `visit` returns false to stop;
// the walk returns whether it ran to the end. `expandVariantRect` writes the indices with it and `render::addAnimatedVariants` asks whether any run touches the rectangle.
template <class Visit>
bool forEachRunTexelIn(const CourseTexture& base, const PagePatch& patch, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, Visit&& visit) {
  for (const IndexRun& run : patch.runs) {
    if (run.level >= base.levels.size()) continue;
    const std::uint32_t levelWidth = base.levels[run.level].width;
    const std::uint32_t x0 = x >> run.level, y0 = y >> run.level, w = std::max(1u, width >> run.level), h = std::max(1u, height >> run.level);
    for (std::size_t i = 0; i < run.indices.size(); ++i) {
      const std::uint32_t position = run.offset + static_cast<std::uint32_t>(i);
      const std::uint32_t px = position % levelWidth, py = position / levelWidth;
      if (px < x0 || px >= x0 + w || py < y0 || py >= y0 + h) continue;
      if (!visit(run.level, px - x0, py - y0, run.indices[i])) return false;
    }
  }
  return true;
}

}  // namespace kamata::assets
