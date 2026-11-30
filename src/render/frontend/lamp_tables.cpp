#include "render/frontend/lamp_tables.h"

#include <cstddef>

#include "core/trig.h"

namespace kamata::render {

namespace {

// The ring's angle step and start (`0x332D68`, `0x332D6C`) and the radii of the four shapes (`0x332D70` and the next words; the star's three: the vertical spikes, the even points, the odd ones).
constexpr float kStep = kLampRingStep, kStart = kLampRingStart;
constexpr float kDiscRadius = kLampDiscRadius, kSpikeRadius = 63.0f, kEvenRadius = 1.82f, kOddRadius = 17.5f, kWideRadius = 70.0f, kNarrowRadius = 35.0f;
// The points the star's vertical spikes are at (the angles -pi/2 and pi/2).
constexpr std::size_t kUpSpike = 3, kDownSpike = 9;

std::array<float, 2> ringPoint(std::size_t i, float radius) {
  const float angle = static_cast<float>(i) * kStep + kStart;
  return {core::gameCos(angle) * radius, core::gameSin(angle) * radius * kLampRingYScale};   // y in field lines
}

// The fades' arguments: `i pi / 15 -/+ pi / 2` (the game's constants are not read: this form, and `i x (pi / 15)`, give all thirty values of the game's tables, the product of `i` and the float 0.2094395 gives three of them wrong).
constexpr float kPi = 3.1415927f, kHalfPi = 1.5707964f;

}  // namespace

LampTables makeLampTables() {
  LampTables t;
  for (std::size_t i = 0; i < 12; ++i) {
    const float star = i == kUpSpike || i == kDownSpike ? kSpikeRadius : (i % 2 == 0 ? kEvenRadius : kOddRadius);
    t.disc[i] = ringPoint(i, kDiscRadius);
    t.star[i] = ringPoint(i, star);
    t.wide[i] = ringPoint(i, kWideRadius);
    t.narrow[i] = ringPoint(i, kNarrowRadius);
  }
  t.disc[12] = t.disc[0];
  t.star[12] = t.star[0];
  t.wide[12] = t.wide[0];
  t.narrow[12] = t.narrow[0];
  return t;
}

GlowTables makeGlowTables() {
  constexpr float kStreak = 18.0f, kOdd = 5.0f, kHalo = 10.0f;
  constexpr std::size_t kUpStreak = 3, kDownStreak = 9;   // the angles -pi/2 and pi/2
  GlowTables t;
  for (std::size_t i = 0; i < 12; ++i) {
    const float angle = static_cast<float>(i) * kStep + kStart;
    const float sine = core::gameSin(angle), cosine = core::gameCos(angle);
    // `0x224C68`: the cosine in x (`0x2CB1E8`) and the sine halved in y (`0x2CB3D8`), as the course's lamps' tables (`0x21B740`).
    t.disc[i] = {cosine * kGlowDiscRadius, sine * kGlowDiscRadius * kLampRingYScale};
    // The star's point is made at radius one and then stretched (the game's order: the half of the sine first).
    const float factor = i == kUpStreak || i == kDownStreak ? kStreak : (i % 2 == 0 ? kGlowDiscRadius : kOdd);
    t.star[i] = {cosine * factor, sine * kLampRingYScale * factor};
    t.ring[i] = {cosine * kHalo, sine * kHalo * kLampRingYScale};
  }
  t.disc[12] = t.disc[0];
  t.star[12] = t.star[0];
  t.ring[12] = t.ring[0];
  return t;
}

BlinkTables makeBlinkTables() {
  BlinkTables t;
  for (std::size_t i = 0; i < 15; ++i) {
    const float x = (static_cast<float>(i) * kPi) / 15.0f;
    t.fadeIn[i] = static_cast<std::uint8_t>(static_cast<std::int32_t>(core::gameSin(x - kHalfPi) * 64.0f + 64.0f));
    t.fadeOut[i] = static_cast<std::uint8_t>(static_cast<std::int32_t>(core::gameSin(x + kHalfPi) * 64.0f + 64.0f));
  }
  return t;
}

std::uint8_t glareAlpha(const BlinkTables& tables, std::int32_t phase, std::int32_t selector, std::uint32_t raceTicks) {
  if (selector < 0) return 128;
  const std::int32_t period = selector == 0 ? 90 : 120;
  const std::int32_t clock = static_cast<std::int32_t>(raceTicks % static_cast<std::uint32_t>(period));
  std::int32_t t = phase + clock;
  if (t >= period) t -= period;
  if (t < 15) return tables.fadeIn[static_cast<std::size_t>(t)];
  if (t < 75) return 128;
  if (t < 90) return tables.fadeOut[static_cast<std::size_t>(t - 75)];
  return 0;
}

std::uint8_t stripAlpha(const BlinkTables& tables, std::int32_t phase, std::uint32_t raceTicks) {
  constexpr std::int32_t kPeriod = 60;
  std::int32_t t = phase + static_cast<std::int32_t>(raceTicks % static_cast<std::uint32_t>(kPeriod));
  if (t >= kPeriod) t -= kPeriod;
  if (t < 15) return tables.fadeIn[static_cast<std::size_t>(t)];
  if (t < 30) return 128;
  if (t < 45) return tables.fadeOut[static_cast<std::size_t>(t - 30)];
  return 0;
}

}  // namespace kamata::render
