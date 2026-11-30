#pragma once
// What of each texture a course's draws sample, for the check of the texture lift (the loader does not call this: it needs only the
// requests of course_texture_requests.h). For every distinct TextureKey of a textured material in the course's blocks (strips,
// billboards, flare sprites) and its sky, in ascending order of key, the texels some draw reads. A key names a texture of its
// register's size, many draws of an atlas sample small pieces of it, and the chain uploads only those: a texel a draw samples that no
// chain wrote is what the check looks for (`kamatatool course-assets-survey`; like geometry_check.h it is measurement code in the
// library, D53).
#include <cstdint>
#include <vector>

#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/material.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

struct TextureUse {
  TextureKey key;
  std::uint32_t width = 0, height = 0;  // the key's size, in texels
  // One bit a texel, row after row (bit x of row y is bit (y * width + x) % 64 of word (y * width + x) / 64): set when some draw with
  // this key can sample the texel. A triangle samples the bounding rectangle of its texture coordinates, widened to the whole axis
  // where the draw's wrap mode repeats a coordinate outside 0 to 1 or takes a region, clipped where it clamps. No allowance for
  // filtering.
  std::vector<std::uint64_t> sampled;
  std::uint8_t extraLevels = 0;  // the most mip levels after the first that any draw with this key asks for (0: the first only)

  bool samples(std::uint32_t x, std::uint32_t y) const {
    const std::uint64_t bit = std::uint64_t{y} * width + x;
    return (sampled[bit / 64] >> (bit % 64)) & 1u;
  }
};

// Fails, naming the draw, for a draw that mipmaps with level addresses of its own (the stream writes none: the levels follow the first,
// as texture/course_texture_reader.h reads them).
core::Outcome<std::vector<TextureUse>> courseTextureCoverage(const CourseGeometry& course);

// The same for the props' parts: the textures they sample from the memory the course's chain and the props' own chains compose.
core::Outcome<std::vector<TextureUse>> coursePropsTextureCoverage(const CourseProps& props);

}  // namespace kamata::assets::geometry
