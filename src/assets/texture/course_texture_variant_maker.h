#pragma once
// Making the animated props' variants (`CourseTextureVariants`, course_texture_variants.h) from the course's texture memory and the props file's chains. Kept apart from the plain data so that the image memory
// (`gs::ImageMemory`) and the chain interpreter reach only what makes them, at load: the renderer's assets, the survey tool and the tests include this; the scene and the host see the data alone (D55).
#include <cstdint>
#include <span>

#include "assets/geometry/course_texture_requests.h"
#include "assets/texture/course_texture_variants.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"

namespace kamata::assets {

// Plays the props file's 24 chains (`propChains`, in the file's order) one at a time over a copy of `base` (the memory the course's chain composed; each after its group's default, which leaves the registers a chain
// of the group needs) and keeps what each changes in the pages and palettes the requests name. Empty `propChains`: no variants. Fails for a props file with another count of chains, a chain that cannot be played
// and a key that is not 4-bit indexed.
core::Outcome<CourseTextureVariants> makeCourseTextureVariants(const gs::ImageMemory& base, std::span<const std::span<const std::uint8_t>> propChains, std::span<const geometry::TextureRequest> requests,
                                                               unsigned threads);

}  // namespace kamata::assets
