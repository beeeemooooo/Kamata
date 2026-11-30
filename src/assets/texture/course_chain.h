#pragma once
// The texture chain of a course file (docs/formats/COURSE_MODEL.md, 8): the bytes from header word 3 to the end of the file. Unlike
// a car's chain it is not a bare stream of GIF packets: the game sends it with one DMA transfer, so it is blocks, each a 16-byte
// transfer tag whose upper half is a vector-unit "direct" code naming how many quadwords of GIF packets follow, and a closing
// "return" tag. A packet may start in one block and end in the next, so the blocks' data is one stream.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// Which transfer codes a block may carry: the course's files use only the high-priority direct code, the HUD's files that or the plain direct code.
enum class DirectCodes : std::uint8_t { HighPriorityOnly, Either };

// The GIF stream the blocks of `chain` carry, joined. Strict: the only block the data holds is the "cnt" tag with no address and an
// interrupt-free, no-prefix form whose upper half is a no-op and a direct code (as `codes` allows) with the block's own quadword count,
// and the only closing tag is a "ret" tag with no quadwords at the very end of the chain. Anything else fails with the byte offset.
core::Outcome<std::vector<std::uint8_t>> extractChainGifStream(std::span<const std::uint8_t> chain, DirectCodes codes = DirectCodes::HighPriorityOnly);

}  // namespace kamata::assets
