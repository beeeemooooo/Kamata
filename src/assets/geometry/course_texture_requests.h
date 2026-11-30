#pragma once
// The textures a course's draws ask the texture lift for: every distinct TextureKey of a textured draw of its blocks (strips,
// billboards, flare sprites) and its sky, with the number of mip levels after the first that its draws use, in ascending order of key.
// The loader gives them to the texture lift (assets/texture/course_textures.h); the props' parts ask for theirs the same way, and the
// redraw batches' texture (course_redraw_texture.h) is one more request of no extra levels.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/texture_key.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

struct TextureRequest {
  TextureKey key;
  std::uint8_t extraLevels = 0;  // mip levels after the first: the most any draw with this key asks for (0: the first only)
};

struct TextureRequests {
  std::vector<TextureRequest> requests;
  // Textured draws whose texture register was written as zero: no picture (some props' blocks), nothing to read, and no request.
  std::size_t drawsWithoutPicture = 0;
};

// Fails, naming the block, pass and range, for a draw that mipmaps with level addresses of its own (the stream writes none: the levels
// follow the first, as texture/course_texture_reader.h reads them).
core::Outcome<TextureRequests> courseTextureRequests(const CourseGeometry& course);
core::Outcome<TextureRequests> coursePropsTextureRequests(const CourseProps& props);

// Every texture a race of the course asks for: the course's, the props' and the window glass's redraw picture `redraw`, in that order, with the course's memory's levels asked as the draws ask them (the one list the renderer's assets and the
// animated props' survey both read).
core::Outcome<std::vector<TextureRequest>> raceTextureRequests(const CourseGeometry& course, const CourseProps& props, const TextureKey& redraw);

}  // namespace kamata::assets::geometry
