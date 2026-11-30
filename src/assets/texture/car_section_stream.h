#pragma once
// The GIF stream a section of a car's texture file sends to the graphics chip (docs/formats/CAR_PAINT.md, 3). A section is a DMA chain: the
// first 0x440 bytes are the palette upload, and from 0x440 on blocks of tags, each a 16-byte transfer tag (the chain goes to the GIF channel, which reads
// the tag's lower half only): a "cnt" tag carries its data after it, a "ref" tag names it (a section-relative offset for the
// palette, the address in the user's executable for a number's glyph, which the paint wrote), and a closing "ret" tag ends it. The data of all
// the blocks is one stream, which the chain interpreter plays. Stateless: the result is a function of the bytes and the executable.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "core/outcome.h"

namespace kamata::assets {

// The stream of the chain whose first tag is at `first` in `file`: the tags are walked ("cnt" and "ref" blocks, with no flags and no interrupt) to the "ret" tag and the
// blocks' data joined. A "ref" block's address names the executable's bytes when `image` (may be null) holds them and otherwise is an offset from `base`. Fails with the offset for any
// other tag, a block outside the file or the executable, or a chain that never closes.
core::Outcome<std::vector<std::uint8_t>> carChainStream(std::span<const std::uint8_t> file, std::size_t first, std::size_t base, const ExecutableImage* image);

// The stream of section `section` (0 to 5) of the texture file `file` (as the disc holds it, after `paintCarTextureFile` for a painted car). The tags
// are walked from the section's start + 0x440 ("cnt" and "ref" blocks, with no flags and no interrupt),
// to the "ret" tag. Fails with the offset for any other tag, a block outside the file or the executable, or a chain that never closes.
core::Outcome<std::vector<std::uint8_t>> carSectionStream(std::span<const std::uint8_t> file, std::size_t section, const ExecutableImage& image);

}  // namespace kamata::assets
