#pragma once
// Walks the packets of a chain: the stream of 16-byte tags and data that the game sends to the graphics chip's GIF port
// (docs/formats/GS_IMAGE_MEMORY.md, 3). It cuts the stream into what the chip is given and hands each piece to a sink, in order:
// a register write, or a run of image data. It knows one register (PRIM, which a tag can set) and holds no state of the chip.
#include <cstdint>
#include <span>

#include "core/status.h"

namespace kamata::assets::gs {

class GifSink {
 public:
  virtual ~GifSink() = default;
  // One write of `value` to the register at `address` (the chip's register address, 0 to 0x7F).
  virtual core::Status writeRegister(std::uint32_t address, std::uint64_t value) = 0;
  // Image data for the transfer in progress: a whole number of quadwords, as one IMAGE packet carries it.
  virtual core::Status imageData(std::span<const std::uint8_t> bytes) = 0;
};

// Feeds the stream to `sink`. The stream is packets one after another (the EOP bit that ends a packet changes nothing here: the stored chains hold several), each a tag followed by the data it announces; the formats it
// accepts are PACKED data of address-and-data pairs, REGLIST data of 64-bit register values, and IMAGE data. Anything else (another
// PACKED register, a disabled tag), or a stream that ends inside a packet, fails with the byte offset. The first failure of the
// sink stops the walk and is returned.
core::Status walkGifStream(std::span<const std::uint8_t> stream, GifSink& sink);

}  // namespace kamata::assets::gs
