#include "render/post/plan/resolve_inputs.h"

#include <cmath>
#include <string>


namespace kamata::render {

namespace {

// The bits of a half: exponent 31 is infinity or not a number.
bool halfIsFinite(std::uint16_t half) { return ((half >> 10) & 0x1Fu) != 31u; }

std::uint16_t halfAt(std::span<const std::uint8_t> bytes, std::size_t index) { return static_cast<std::uint16_t>(bytes[index * 2] | (bytes[index * 2 + 1] << 8)); }

core::Status sizeIs(const char* what, std::size_t have, std::size_t want) {
  if (have == want) return core::done();
  return core::failed(std::string(what) + " has " + std::to_string(have) + " bytes, not " + std::to_string(want) + ": the target is missing or of another size");
}

}  // namespace

core::Status checkResolveInputs(const ResolveInputBytes& in) {
  const std::size_t pixels = static_cast<std::size_t>(in.width) * in.height;
  if (pixels == 0) return core::failed("the render size is zero");
  if (core::Status s = sizeIs("the colour", in.colour.size(), pixels * 8); !s.ok()) return s;
  if (core::Status s = sizeIs("the motion vectors", in.motion.size(), pixels * 4); !s.ok()) return s;
  if (core::Status s = sizeIs("the reactive mask", in.reactive.size(), pixels); !s.ok()) return s;
  if (!in.depthPresent) return core::failed("the depth target is missing, or not the size and format the passes need");

  // Colour: finite, not one value, with light in it.
  std::size_t lit = 0, differing = 0;
  for (std::size_t p = 0; p < pixels; ++p) {
    bool anyLight = false, same = true;
    for (std::size_t c = 0; c < 4; ++c) {
      const std::uint16_t half = halfAt(in.colour, p * 4 + c);
      if (!halfIsFinite(half)) return core::failed("the colour has a texel that is infinite or not a number (pixel " + std::to_string(p) + ")");
      if (c < 3 && (half & 0x7FFFu) != 0) anyLight = true;
      if (half != halfAt(in.colour, c)) same = false;
    }
    if (anyLight) ++lit;
    if (!same) ++differing;
  }
  if (lit * 100 < pixels) return core::failed("the colour is black: under 1 % of its pixels have any light");
  if (differing == 0) return core::failed("the colour is a single value over the whole picture");

  // Motion vectors: finite (zero everywhere is a still camera and a still scene: legal).
  for (std::size_t i = 0; i < pixels * 2; ++i) {
    if (!halfIsFinite(halfAt(in.motion, i))) return core::failed("the motion vectors have a value that is infinite or not a number (component " + std::to_string(i) + ")");
  }

  if (in.jitterExpected) {
    if (in.jitterX == 0.0f && in.jitterY == 0.0f) return core::failed("the projection is not jittered: the offset of this frame is zero");
    // A pixel is two clip units over the size (build_frame.cpp), so half a pixel is one over the size.
    if (!(std::fabs(in.jitterX) <= 1.0f / static_cast<float>(in.width) && std::fabs(in.jitterY) <= 1.0f / static_cast<float>(in.height))) {
      return core::failed("the jitter is beyond half a pixel");
    }
  }

  return core::done();
}

}  // namespace kamata::render
