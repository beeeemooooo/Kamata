#include "assets/texture/sprite_fill.h"

#include <algorithm>
#include <string>

#include "core/hash.h"

namespace kamata::assets::gs {

namespace {

constexpr std::uint32_t kPrimitiveSprite = 6;
constexpr std::uint64_t kPrimTextureBit = 1u << 4;
constexpr std::uint64_t kPrimFogBit = 1u << 5;
constexpr std::uint64_t kPrimBlendBit = 1u << 6;
constexpr std::uint64_t kPrimAntiAliasBit = 1u << 7;
constexpr std::uint64_t kPrimContextBit = 1u << 9;
constexpr std::uint32_t kBlocksPerFramePage = 32;  // FRAME's base is in pages of 32 blocks
constexpr std::uint32_t kFixedPointOne = 16;      // vertex coordinates have four fractional bits

}  // namespace

bool SpriteFill::ownsRegister(std::uint32_t address) {
  switch (address) {
    case kPrim: case kRgbaq: case kXyz2: case kXyOffset2: case kPrModeCont: case kTexFlush: case kScissor2: case kTest2: case kFrame2: return true;
    default: return false;
  }
}

core::Status SpriteFill::writeRegister(std::uint32_t address, std::uint64_t value) {
  switch (address) {
    case kPrim: prim_ = value; haveFirstCorner_ = false; return core::done();
    case kRgbaq: colour_ = value; return core::done();
    case kXyOffset2: offset_ = value; return core::done();
    case kPrModeCont: modeControl_ = value; return core::done();
    case kScissor2: scissor_ = value; return core::done();
    case kTest2: test_ = value; return core::done();
    case kFrame2: frame_ = value; return core::done();
    case kTexFlush: return core::done();
    case kXyz2: return draw(value);
    default: return core::failed("sprite fill: no register at 0x" + core::toHexNumber(address));
  }
}

core::Status SpriteFill::draw(std::uint64_t corner) {
  if (!haveFirstCorner_) {
    firstCorner_ = corner;
    haveFirstCorner_ = true;
    return core::done();
  }
  haveFirstCorner_ = false;

  // The state the rectangle write stands for: a flat 32-bit sprite in context 2 with nothing else switched on.
  if ((prim_ & 7) != kPrimitiveSprite) return core::failed("sprite fill: primitive type " + std::to_string(prim_ & 7) + " is not a sprite");
  if ((prim_ & (kPrimTextureBit | kPrimFogBit | kPrimBlendBit | kPrimAntiAliasBit)) != 0) return core::failed("sprite fill: PRIM asks for a texture, fog, blending or anti-aliasing");
  if ((prim_ & kPrimContextBit) == 0) return core::failed("sprite fill: PRIM selects context 1, whose registers the chains never set");
  if ((modeControl_ & 1) == 0) return core::failed("sprite fill: PRMODECONT does not take the attributes from PRIM");
  if (test_ != 0) return core::failed("sprite fill: TEST_2 enables an alpha, destination-alpha or depth test");
  if (((frame_ >> 24) & 63) != static_cast<std::uint64_t>(PixelFormat::Ct32)) return core::failed("sprite fill: the frame is not 32-bit colour");
  if ((frame_ >> 32) != 0) return core::failed("sprite fill: FRAME_2 masks bits of the frame");
  const std::uint32_t widthIn64 = static_cast<std::uint32_t>((frame_ >> 16) & 63);
  if (widthIn64 == 0) return core::failed("sprite fill: a frame of width 0");

  const std::uint32_t offsetX = static_cast<std::uint32_t>(offset_ & 0xFFFF), offsetY = static_cast<std::uint32_t>((offset_ >> 32) & 0xFFFF);
  const std::uint32_t xs[2] = {static_cast<std::uint32_t>(firstCorner_ & 0xFFFF), static_cast<std::uint32_t>(corner & 0xFFFF)};
  const std::uint32_t ys[2] = {static_cast<std::uint32_t>((firstCorner_ >> 16) & 0xFFFF), static_cast<std::uint32_t>((corner >> 16) & 0xFFFF)};
  for (int i = 0; i < 2; ++i) {
    if (xs[i] < offsetX || ys[i] < offsetY) return core::failed("sprite fill: a corner left of or above the drawing offset");
    if ((xs[i] - offsetX) % kFixedPointOne != 0 || (ys[i] - offsetY) % kFixedPointOne != 0) return core::failed("sprite fill: a corner that is not on a pixel edge");
  }
  // A sprite covers the pixels between its corners, the second edge excluded.
  const std::uint32_t left = (std::min(xs[0], xs[1]) - offsetX) / kFixedPointOne, right = (std::max(xs[0], xs[1]) - offsetX) / kFixedPointOne;
  const std::uint32_t top = (std::min(ys[0], ys[1]) - offsetY) / kFixedPointOne, bottom = (std::max(ys[0], ys[1]) - offsetY) / kFixedPointOne;
  // The scissor box is inclusive on all four sides.
  const std::uint32_t scissorLeft = static_cast<std::uint32_t>(scissor_ & 0x7FF), scissorRight = static_cast<std::uint32_t>((scissor_ >> 16) & 0x7FF);
  const std::uint32_t scissorTop = static_cast<std::uint32_t>((scissor_ >> 32) & 0x7FF), scissorBottom = static_cast<std::uint32_t>((scissor_ >> 48) & 0x7FF);
  if (right <= left || bottom <= top) return core::done();
  const std::uint32_t x0 = std::max(left, scissorLeft), x1 = std::min(right - 1, scissorRight);
  const std::uint32_t y0 = std::max(top, scissorTop), y1 = std::min(bottom - 1, scissorBottom);
  if (x0 > x1 || y0 > y1) return core::done();
  if (x1 >= widthIn64 * 64) return core::failed("sprite fill: the rectangle reaches past the frame's width");

  // RGBAQ holds red, green, blue and alpha in its low four bytes, which are the frame word's bytes.
  const std::uint32_t word = static_cast<std::uint32_t>(colour_ & 0xFFFFFFFFu);
  PixelBuffer frame;
  frame.format = PixelFormat::Ct32;
  frame.basePointer = static_cast<std::uint32_t>(frame_ & 0x1FF) * kBlocksPerFramePage;
  frame.widthIn64 = widthIn64;
  memory_.fillRect(frame, x0, y0, x1 - x0 + 1, y1 - y0 + 1, word);
  return core::done();
}

}  // namespace kamata::assets::gs
