// The check of the temporal resolve's inputs (src/render/post/plan/resolve_inputs.h): made-up targets, no device. Each case protects one way a frame's inputs go missing or empty
// that no number of the resolve would show on a frame with no history.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "render/post/plan/resolve_inputs.h"

using namespace kamata::render;

namespace {

constexpr std::uint32_t kW = 64, kH = 48;
constexpr std::uint16_t kHalfOne = 0x3C00, kHalfHalf = 0x3800, kHalfInf = 0x7C00;

struct Targets {
  std::vector<std::uint8_t> colour, motion, reactive;
  Targets() : colour(std::size_t{kW} * kH * 8), motion(std::size_t{kW} * kH * 4), reactive(std::size_t{kW} * kH) {
    for (std::size_t p = 0; p < std::size_t{kW} * kH; ++p) setColour(p, (p % 7 == 0) ? kHalfOne : kHalfHalf);
  }
  void setColour(std::size_t pixel, std::uint16_t rgb) {
    for (std::size_t c = 0; c < 4; ++c) {
      const std::uint16_t value = c < 3 ? rgb : kHalfOne;
      colour[(pixel * 4 + c) * 2] = static_cast<std::uint8_t>(value & 0xFF);
      colour[(pixel * 4 + c) * 2 + 1] = static_cast<std::uint8_t>(value >> 8);
    }
  }
  ResolveInputBytes view() const {
    ResolveInputBytes in;
    in.width = kW;
    in.height = kH;
    in.colour = colour;
    in.motion = motion;
    in.reactive = reactive;
    in.depthPresent = true;
    in.jitterExpected = true;
    in.jitterX = 0.0f;
    in.jitterY = 0.01f;
    return in;
  }
};

bool refusedWith(const ResolveInputBytes& in, const char* mention) {
  const auto status = checkResolveInputs(in);
  return !status.ok() && status.error.find(mention) != std::string::npos;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runResolveInputsUnit() {
  const Targets good;
  CHECK(checkResolveInputs(good.view()).ok());   // all five inputs there and holding something

  // A target of the wrong size (never bound, or made for another picture) is named.
  Targets shortColour = good;
  shortColour.colour.resize(shortColour.colour.size() - 8);
  CHECK(refusedWith(shortColour.view(), "colour"));
  Targets noMotion = good;
  noMotion.motion.clear();
  CHECK(refusedWith(noMotion.view(), "motion"));
  Targets noMask = good;
  noMask.reactive.clear();
  CHECK(refusedWith(noMask.view(), "reactive"));
  ResolveInputBytes noDepth = good.view();
  noDepth.depthPresent = false;
  CHECK(refusedWith(noDepth, "depth"));

  // A colour target that was cleared and never drawn, or drawn with one value, or with a NaN or infinity in it.
  Targets black = good;
  for (std::size_t p = 0; p < std::size_t{kW} * kH; ++p) black.setColour(p, 0);
  CHECK(refusedWith(black.view(), "black"));
  Targets flat = good;
  for (std::size_t p = 0; p < std::size_t{kW} * kH; ++p) flat.setColour(p, kHalfHalf);
  CHECK(refusedWith(flat.view(), "single value"));
  Targets infinite = good;
  infinite.setColour(100, kHalfInf);
  CHECK(refusedWith(infinite.view(), "infinite"));

  // Motion vectors that are not finite; zero everywhere is a still scene and passes.
  Targets badMotion = good;
  badMotion.motion[2] = 0x00;
  badMotion.motion[3] = 0x7C;
  CHECK(refusedWith(badMotion.view(), "motion"));

  // The jitter: zero where it is expected is a projection that was not jittered; where it is not expected, anything goes.
  ResolveInputBytes unjittered = good.view();
  unjittered.jitterY = 0.0f;
  CHECK(refusedWith(unjittered, "jittered"));
  unjittered.jitterExpected = false;
  CHECK(checkResolveInputs(unjittered).ok());

  // A jitter beyond half a pixel (one over the size, in clip units) is not a sub-pixel offset.
  ResolveInputBytes wide = good.view();
  wide.jitterX = 2.0f / kW;
  CHECK(refusedWith(wide, "half a pixel"));
  wide.jitterX = 0.9f / kW;
  CHECK(checkResolveInputs(wide).ok());
  return g_failures == 0 ? 0 : 1;
}
