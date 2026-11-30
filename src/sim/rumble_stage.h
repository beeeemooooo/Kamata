#pragma once
// 0x204018, its first entry, over the car and its player's pad record: a car in a race rumbles the pad when its wheels are working hard
// (wheel_rumble.h has the arithmetic and the roles), and asks the pad's channel for a bump when it has gone through the course's edge or touched
// another car. The channel is the pad stages' (pad_vibration_stage.h): both requests are converted children over the same pad record, called
// directly (simstate.md 7.3.3). The car is read, never stored. The fields are named in docs/behaviour/car-fields.tsv and its fragments.
#include <cstddef>
#include <cstdint>
#include <optional>

#include "sim/car_record.h"
#include "sim/pad_record.h"
#include "sim/pad_vibration_stage.h"
#include "sim/wheel_rumble.h"

namespace kamata::sim {

// The level the channel is asked for when the car has gone through the course's edge (the game's constant).
inline constexpr std::uint32_t kEdgeBumpLevel = 0x78;

// The race record's words the rumble reads: the game's mode and the input mode that gate it (it is looked at while the mode is 2 or 3 and the input mode
// is under 5), and the silence word that blocks the pad's requests.
struct RumbleGate {
  std::int32_t gameMode, inputMode;
  std::uint32_t silence;
};

// `limits` are the data section's three floats.
inline void stepCarRumble(const Car& car, Pad& pad, const RumbleLimits& limits, const RumbleGate& gate) {
  const std::int32_t gameMode = gate.gameMode;
  const std::int32_t silence = static_cast<std::int32_t>(gate.silence);
  if (!rumbleActive(gameMode, gate.inputMode)) return;
  const auto rate = [&car](std::size_t wheel) { return car.wheels[wheel].suspension.travelRateChange; };
  const float smaller = smallerMean(pairMean(rate(0), rate(1)), pairMean(rate(2), rate(3)));
  const std::optional<std::uint32_t> strength = rumbleStrength(smaller, limits);
  if (strength && rumbleRaises(pad.channelPeak, *strength)) applyPadChannel(pad, 0, *strength);
  const std::uint32_t mode = static_cast<std::uint32_t>(gameMode);
  if (static_cast<std::int16_t>(car.againstEdge) != 0) askPadChannel(pad, mode, silence, 1, kEdgeBumpLevel);
  if (car.contacts != 0) askPadChannel(pad, mode, silence, 1, static_cast<std::uint32_t>(car.impact));
}

}  // namespace kamata::sim
