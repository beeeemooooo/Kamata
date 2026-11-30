#pragma once
// The opening cinematic's colour grade as the pass draws it (docs/behaviour/cinematic.md 3.6; the game's 0x2478C0, 0x242F50, 0x242FB0, 0x247DE0): from the six numbers of the call (`view::ColourGradeFacts`) to the
// tone curve's two coefficients and the nine factors that mix the curved channels, in the integer steps the game takes (the colour words are bytes: the lerp and the gain truncate to bytes, 0x80 is one). Pure plain
// float, so the stream's hash holds on both compilers.
#include "render/frontend/command_stream.h"
#include "view/view_facts.h"

namespace kamata::render {

// `ColourGrade` of `facts`: off when the facts are off. The blend is clamped to 0 to 1 (the game's own clamp: 0 turns the picture into its luminance, 1 keeps the channels).
ColourGrade planColourGrade(const view::ColourGradeFacts& facts);

// The curve at the byte `index` as a byte (the game's 256-entry table of 0x247DE0: the cubic `s^3 + A s (1-s)^2 + B s^2 (1-s)` of s = index / 255, times 255, cut to a whole number and held to 0 to 255). The shader
// computes the same; this is the reference the unit test checks it by.
std::uint32_t gradeCurveByte(const ColourGrade& grade, std::uint32_t index);

}  // namespace kamata::render
