#include "render/hud/needle_angle.h"

#include "core/float_bits.h"

namespace kamata::render::hud {
namespace {

// The game's two constants beside its angle code: pi and two pi as single floats (0x3333B8 and 0x3333BC).
constexpr float kPi = core::bitsToFloat(0x40490FDBu);
constexpr float kTwoPi = core::bitsToFloat(0x40C90FDBu);

// The difference of two revs as the original takes it (`subu`: wraps instead of overflowing).
std::int32_t wrappingDifference(std::int32_t a, std::int32_t b) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b)); }

}  // namespace

float needleAngle(const assets::HudNeedleRule& rule, std::int32_t revs) {
  const std::int32_t low = rule.low, high = rule.high;
  float angle = 0.0f;
  if (high < revs) {
    angle = static_cast<float>(high - low) * rule.slopeMiddle + static_cast<float>(wrappingDifference(revs, high)) * rule.slopeAbove;
  } else {
    const float slope = revs < low ? rule.slopeBelow : rule.slopeMiddle;
    angle = static_cast<float>(wrappingDifference(revs, low)) * slope;
  }
  if (kPi <= angle) angle = angle - kTwoPi;
  return angle;
}

}  // namespace kamata::render::hud
