#pragma once
// The inputs of the temporal resolve, checked (K3 plan section 1, "first-frame TAA inputs"): on every frame, the jittered colour, the depth, the motion vectors and the reactive mask
// must be present, and the colour must hold light and a picture, the vectors must be numbers and the projection must be jittered. (The HUD target is the composition's input, not the
// resolve's: `hud::checkHudCoverage`.) A frame whose history is empty (the first, or after a cut) is resolved from these alone, so a pass that did not run or a target that was never
// bound would look right to every number the resolve reports. Pure: integers and bit tests over the bytes the caller read back (`render::readTexture` rows), no graphics API.
#include <cstdint>
#include <span>

#include "core/status.h"

namespace kamata::render {

struct ResolveInputBytes {
  std::uint32_t width = 0, height = 0;
  std::span<const std::uint8_t> colour;     // RGBA16F, tightly packed rows (the scene's jittered colour)
  std::span<const std::uint8_t> motion;     // RG16F (motion vectors, texture units)
  std::span<const std::uint8_t> reactive;   // R8 (the reactive mask)
  bool depthPresent = false;                // the depth target exists (the caller checked its size and format; it cannot be read back: D32S8)
  bool jitterExpected = false;              // the settings jitter: this frame's offset must be a sub-pixel one that is not zero
  float jitterX = 0.0f, jitterY = 0.0f;     // this frame's offset in clip units (`FrameConstants::jitter`)
};

// Ok when every input is there and non-trivial; otherwise a message naming the first that is not: a size that does not match its bytes, colour that is one value or has no light in
// it or has a half that is infinite or not a number, motion vectors that are not finite, a missing depth, a jitter of zero (or beyond a pixel), a HUD that is not a race HUD
// (`hud::checkHudCoverage`).
core::Status checkResolveInputs(const ResolveInputBytes& inputs);

}  // namespace kamata::render
