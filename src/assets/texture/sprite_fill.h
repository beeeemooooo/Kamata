#pragma once
// The one drawing the car texture chains do: a rectangle of a flat colour written into a 32-bit frame (a "sprite" with no
// texture, blend, fog, test or mask), which the chains use to clear and paint areas of the car texture cache
// (docs/formats/GS_IMAGE_MEMORY.md, 5). It is a rectangle write, not a rasteriser: every register state that would need more
// (a texture, a blend, a test, a write mask, fractional corners, another primitive) is refused with a message.
#include <cstdint>

#include "assets/texture/gs_address.h"
#include "assets/texture/gs_image_memory.h"
#include "core/status.h"

namespace kamata::assets::gs {

class SpriteFill {
 public:
  static constexpr std::uint32_t kPrim = 0x00;
  static constexpr std::uint32_t kRgbaq = 0x01;
  static constexpr std::uint32_t kXyz2 = 0x05;
  static constexpr std::uint32_t kXyOffset2 = 0x19;
  static constexpr std::uint32_t kPrModeCont = 0x1A;
  static constexpr std::uint32_t kTexFlush = 0x3F;
  static constexpr std::uint32_t kScissor2 = 0x41;
  static constexpr std::uint32_t kTest2 = 0x48;
  static constexpr std::uint32_t kFrame2 = 0x4D;

  explicit SpriteFill(ImageMemory& memory) : memory_(memory) {}

  static bool ownsRegister(std::uint32_t address);
  // Stores the register; the second corner (XYZ2) draws the rectangle. TEXFLUSH is accepted and does nothing (there is no cache).
  core::Status writeRegister(std::uint32_t address, std::uint64_t value);

 private:
  core::Status draw(std::uint64_t secondCorner);

  ImageMemory& memory_;
  std::uint64_t prim_ = 0;
  std::uint64_t colour_ = 0;
  std::uint64_t firstCorner_ = 0;
  bool haveFirstCorner_ = false;
  std::uint64_t offset_ = 0;
  std::uint64_t modeControl_ = 0;
  std::uint64_t scissor_ = 0;
  std::uint64_t test_ = 0;
  std::uint64_t frame_ = 0;
};

}  // namespace kamata::assets::gs
