#pragma once
// The textures of one course (docs/formats/COURSE_MODEL.md, 8). The course's chain uploads every texel and palette the course uses into
// the graphics chip's memory once, at load, and nothing writes there during a race; this plays the chain on the loader's own image memory
// (gs_image_memory.h), reads each requested key out of it and returns plain CPU textures (course_texture_table.h), so a renderer never
// sees the chip's layout. Chains play at load only (D55); the props file's frame chains (D65) are not played by anything yet.
#include <cstdint>
#include <span>

#include "assets/geometry/course_texture_requests.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/course_texture_table.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"

namespace kamata::assets {

// The loader's entry: plays the course's texture chain (the bytes of the file from its header's word 3 to its end), in order with any
// other chains that upload to the same memory, and reads every request. Requests with the same key are read once with the most levels
// any asks for. The keys are cut into fixed contiguous blocks of about equal work and each texture goes to its own slot, so the result is
// the same for any thread count. Fails with the message of the first thing that cannot be played or read, naming the key.
core::Outcome<CourseTextures> liftCourseTextures(std::span<const std::span<const std::uint8_t>> chains, std::span<const geometry::TextureRequest> requests, unsigned threads,
                                                 DirectCodes codes = DirectCodes::HighPriorityOnly);

// The two halves of it, for the check of the lift (kamatatool course-assets-survey plays the same chains on two memories, one filled
// with zeros and one with 0xFF, to see which texels no chain wrote) and for tests.
// `codes` is the transfer codes the chains' blocks may carry (the scenery objects' chains use both, `DirectCodes`).
core::Outcome<gs::ImageMemory> composeCourseMemory(std::span<const std::span<const std::uint8_t>> chains, std::uint8_t fill = 0, DirectCodes codes = DirectCodes::HighPriorityOnly);
core::Outcome<CourseTextures> readCourseTextures(const gs::ImageMemory& memory, std::span<const geometry::TextureRequest> requests, unsigned threads);

}  // namespace kamata::assets
