#pragma once
// What the host gives the race of one player's pad in one tick (docs/behaviour/pads.md 1): whether a controller is plugged in, its type, the buttons held and the
// analog bytes it reports. It is the sim's `Input` (docs/formats/REPLAY.md 2.2 is its layout in a file), and the pad driver
// (pad_driver_stage.h) makes the pad record from it. Nothing of the controller's protocol is here: the original's driver polls a device through the console's
// library (0x20EDA8, a state machine over the SDK) and the host's input layer takes that place.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/pad_controls.h"
#include "sim/pad_record.h"

namespace kamata::sim {

// The types of controller the game knows: one for each scheme of a player's setup (the type is the row), the value of `Pad::scheme`.
inline constexpr std::uint8_t kPadTypeCount = kPadSchemes;

struct PadSample {
  bool present = false;            // a controller is plugged in at this player's port
  std::uint8_t type = 0;           // 0 digital, 1 and 2 analog (without and with pressure), 3 and 4 the wheels
  std::uint16_t buttons = 0;       // the game's button bits, a bit set while the button is down
  std::array<std::uint8_t, kPadAnalogBytes> analog{};  // the two sticks, then the pressure of each button
};

// The two players' samples of a tick.
using PadSamples = std::array<PadSample, kPadCount>;

// The sample as the replay holds it: 1 byte present (0 or 1), 1 byte type, 2 bytes buttons (little endian), 16 analog bytes.
inline constexpr std::size_t kPadSampleBytes = 4 + kPadAnalogBytes;

inline void encodePadSample(const PadSample& sample, std::span<std::uint8_t, kPadSampleBytes> out) {
  out[0] = sample.present ? 1 : 0;
  out[1] = sample.type;
  out[2] = static_cast<std::uint8_t>(sample.buttons & 0xFF);
  out[3] = static_cast<std::uint8_t>(sample.buttons >> 8);
  for (std::size_t i = 0; i < kPadAnalogBytes; ++i) out[4 + i] = sample.analog[i];
}

// False when the bytes are not a sample: a present flag other than 0 and 1, a type the game does not have, or a sample of an absent pad that is not all zero.
inline bool decodePadSample(std::span<const std::uint8_t, kPadSampleBytes> in, PadSample& out) {
  if (in[0] > 1 || in[1] >= kPadTypeCount) return false;
  PadSample sample;
  sample.present = in[0] == 1;
  sample.type = in[1];
  sample.buttons = static_cast<std::uint16_t>(in[2] | (in[3] << 8));
  for (std::size_t i = 0; i < kPadAnalogBytes; ++i) sample.analog[i] = in[4 + i];
  if (!sample.present && (sample.type != 0 || sample.buttons != 0 || sample.analog != std::array<std::uint8_t, kPadAnalogBytes>{})) return false;
  out = sample;
  return true;
}

}  // namespace kamata::sim
