#pragma once
// Reading the texture a course draw names out of the image memory the course's chain composed (docs/formats/COURSE_MODEL.md, 8).
// A draw names its texture by a TextureKey (assets/geometry/texture_key.h): where its texels and its palette are. Every course texture is
// 4-bit indexed with a 32-bit palette in the first layout [observed: the 4,868 keys of the 15 courses and skies]; a key that says
// anything else is refused by name. A draw that mipmaps also reads smaller copies of the texture, which the chain uploads too.
#include <cstdint>
#include <vector>

#include "assets/geometry/texture_key.h"
#include "assets/texture/course_texture_table.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"

namespace kamata::assets {

// Where a mip level lies: its texels start at block `base` of the memory (blocks of 256 bytes), in a buffer `bufferWidth` units of 64
// texels wide.
struct LevelPlacement {
  std::uint32_t base = 0;
  std::uint32_t bufferWidth = 0;
  std::uint32_t width = 0, height = 0;  // in texels
};

// The blocks a level takes in the run of levels: its area over the 512 texels of a block, at least one.
std::uint32_t levelBlocks(const LevelPlacement& level);

// The placements of the key's first level and the `extraLevels` after it: the levels follow each other in memory from the key's base,
// each starting where the one before ends, half as wide and as high, with the buffer width halved and never below 2 (a page of 4-bit
// texels is 128 wide) [observed in the chains: every mipmapped key's levels were uploaded so, but for one key (D64)]. Arithmetic only: the
// key is not checked.
std::vector<LevelPlacement> courseTextureLevels(const geometry::TextureKey& key, unsigned extraLevels);

// The texture `key` names, read from `memory`, with `extraLevels` levels after the first. Fails, saying which field, for a key that is
// not a 4-bit texture with a 32-bit palette in the first layout, or whose texels or palette lie past the end of the memory.
core::Outcome<CourseTexture> readCourseTexture(const gs::ImageMemory& memory, const geometry::TextureKey& key, unsigned extraLevels);

}  // namespace kamata::assets
