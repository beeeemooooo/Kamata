#pragma once
// The texture of the course's redraw batches (program 0xA0, the glass and glow reflections, docs/formats/COURSE_MODEL.md, 3). The
// stream carries the redraw's new texture coordinates but no texture register: the original's code builds the redraw's draw packet once
// (function 0x21BCF8) with a texture register value that is a constant in its instructions, and the course's chain uploads the picture
// (one 256 x 256 upload of the 4-bit texels, [observed] in the chain of each course). The program reads the constant from those
// instructions in the user's executable at load, as it reads the car level-of-detail tables, so that no game value is stored in it.
#include "assets/file_system.h"
#include "assets/geometry/material.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

// Whose course draw builds the register: the race's (function 0x21BCF8, `GeometryRelease::redrawTextureCodeOffset`) or the opening
// cinematic's (function 0x23EE88, `cinematicRedrawTextureCodeOffset`), which names another picture of the city's chain
// (docs/behaviour/cinematic.md 6.7).
enum class RedrawSite : std::uint8_t { Race, Cinematic };

// The key the redraw batches sample: decoded from the six instructions that make the register value (a load of the top 16 bits, an or,
// a 16-bit shift, an or, a shift, an or, all on one register that is not the zero register), found at the site's offset of the boot
// executable. Fails when the words there are not those instructions.
core::Outcome<TextureKey> readRedrawTexture(FileSystem& files, const ReleaseInfo& release, RedrawSite site);

}  // namespace kamata::assets::geometry
