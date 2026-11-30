#include "render/frontend/colour_grade.h"

#include <algorithm>
#include <cmath>

namespace kamata::render {

namespace {

// The colour words of `0x2478C0`, one for each channel of the picture, their lanes the red, green and blue they add (0x80 is one): the first value of each is the grey mix (the blend 0), the second the identity (the blend 1).
constexpr float kGrey[3][3] = {{0x26, 0x26, 0x26}, {0x4B, 0x4B, 0x4B}, {0x0F, 0x0F, 0x0F}};
constexpr float kKeep[3][3] = {{0x80, 0, 0}, {0, 0x80, 0}, {0, 0, 0x80}};
constexpr float kByteOne = 128.0f;   // the GS's 0x80

float byteOf(float value) { return std::clamp(std::trunc(value), 0.0f, 255.0f); }   // `vftoi0` and the clamp of 0x242F50 and 0x242FB0

}  // namespace

ColourGrade planColourGrade(const view::ColourGradeFacts& facts) {
  ColourGrade out;
  if (!facts.on) return out;
  out.on = true;
  out.flashAdd = facts.flashAdd;
  out.flashMix = facts.flashMix;
  const float blend = facts.blend < 0.0f ? 0.0f : facts.blend;   // (the game's compare also passes a NaN, which then fails the next: the identity words)
  for (std::size_t k = 0; k < 3; ++k) {
    float lane[3];
    for (std::size_t j = 0; j < 3; ++j) {
      const float word = blend < 1.0f ? byteOf((kKeep[k][j] - kGrey[k][j]) * blend + kGrey[k][j]) : kKeep[k][j];   // 0x242F50: lerp, then the bytes
      lane[j] = byteOf(word * facts.gain[j]) / kByteOne;                                                          // 0x242FB0: the gain of the output channel j
    }
    out.mix[k] = {lane[0], lane[1], lane[2], 0.0f};
  }
  if (facts.curveA != 0.0f || facts.curveB != 0.0f) {   // 0x247DE0 makes the curve only for a non-zero pair; the zero pair is the identity
    out.curve = true;
    out.curveA = facts.curveA + 1.0f;
    out.curveB = facts.curveB + 2.0f;
  }
  return out;
}

std::uint32_t gradeCurveByte(const ColourGrade& grade, std::uint32_t index) {
  if (!grade.curve) return index;
  const float s = static_cast<float>(index) / 255.0f, r = 1.0f - s;
  const float value = s * s * s + grade.curveA * s * r * r + grade.curveB * s * s * r;
  return static_cast<std::uint32_t>(byteOf(value * 255.0f));
}

}  // namespace kamata::render
