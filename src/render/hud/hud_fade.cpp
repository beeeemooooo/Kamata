#include "render/hud/hud_fade.h"

namespace kamata::render::hud {
namespace {

constexpr float kLastStep = 19.0f;       // the table's steps are 0 to 19 and `position` runs over 0 to 19
constexpr float kFullTable = static_cast<float>(assets::kFadeFull);   // the original divides by the table's last word, `assets::readHudFadeTable` checks it
constexpr float kInterpolated = 100.0f * kFullTable;                // a hundred hundredths of it (`DAT_00333410` holds 20000.0)

// `0x2583F0(position, length, amplitude)`: the curve at `position` of `length` ticks.
float curve(const FadeTable& table, std::int32_t position, std::int32_t length, std::int32_t amplitude) {
  if (position < 0) return 0.0f;
  std::int32_t last = table[assets::kFadeSteps - 1];
  if (position < length) {
    const float step = static_cast<float>(position) * kLastStep / static_cast<float>(length);
    const std::int32_t index = static_cast<std::int32_t>(step);
    const std::int32_t hundredths = static_cast<std::int32_t>(step * 100.0f) - index * 100;
    const std::size_t at = static_cast<std::size_t>(index);
    if (hundredths != 0) return static_cast<float>((table[at] * (100 - hundredths) + table[at + 1] * hundredths) * amplitude) / kInterpolated;
    last = table[at];
  }
  return static_cast<float>(amplitude * last) / kFullTable;
}

}  // namespace

float fadeRise(const FadeTable& table, std::int32_t position, std::int32_t length, std::int32_t amplitude) { return curve(table, position, length, amplitude); }

std::uint32_t takeAlpha(std::uint32_t alpha, std::int32_t amount) {
  if (amount <= 0) return alpha;
  return alpha < static_cast<std::uint32_t>(amount) ? 0u : alpha - static_cast<std::uint32_t>(amount);
}

std::uint32_t fadedAlpha(float curveValue) { return takeAlpha(kFullAlpha, static_cast<std::int32_t>(127.0f - curveValue)); }

float fadeRamp(const FadeTable& table, std::int32_t timer, std::int32_t riseEnd, std::int32_t holdEnd, std::int32_t end, std::int32_t amplitude) {
  if (timer < 0 || timer >= end) return 0.0f;
  if (timer < riseEnd) return curve(table, timer, riseEnd, amplitude);
  if (timer < holdEnd) return static_cast<float>(amplitude);
  return curve(table, end - timer, end - holdEnd, amplitude);
}

}  // namespace kamata::render::hud
