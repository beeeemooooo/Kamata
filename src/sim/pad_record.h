#pragma once
// The pad record of a player: what the pad says (the buttons of this tick, the presses, the analog bytes, a wheel's position) and what the race tells
// the pad to do (the vibration it is asked for, the channel it is asked on). One record of the table of the pads. The host gives a tick's sample (pad_sample.h:
// the type of the controller, its buttons and analog bytes) and the pad driver (pad_driver_stage.h) makes the record from it, as the original's does; the race
// writes the rest. The table is docs/behaviour/fields-pad.md, the field map tests/v1/thunks/pad_map.h.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::uint32_t kPadAnalogBytes = 16;

struct Pad {
  std::int32_t kind;          // the state of the device's driver (0x6E: the pad is ready)
  std::int32_t connection;    // the mode the device was put in
  std::uint32_t scheme;       // the type of the controller (0 digital, 1 and 2 analog, 3 and 4 the wheels): the row of the player's setup it is driven by
  std::uint16_t buttons;      // this tick's button bits
  std::uint16_t lastButtons;  // last tick's
  std::uint16_t pressedButtons;  // the buttons that went down this tick (the original's +0x20: this tick's and not last tick's)
  std::uint16_t vibrationReady;  // nonzero when the pad can vibrate (the driver asked it, the original's +0x42)
  std::uint16_t channelMode;  // the vibration channel's mode, 1 to 4 (0x20F4C8)
  std::uint16_t channelFirstCount, channelSecondCount, channelThirdCount;  // cleared when a mode is selected
  std::uint16_t outputEnabled;  // set by the vibration entry (0x2115E0)
  std::uint16_t outputKind;     // the vibration's kind (0x20F770)
  std::int16_t wheel;           // a wheel's position, signed
  std::array<std::uint8_t, kPadAnalogBytes> analog;  // the two sticks, then the pressure of each button
  std::uint8_t channelSmall;    // the strongest small motor level asked for on the channel (0x20F5C8)
  std::uint8_t channelPeak;     // the strongest level asked for on the channel
  std::uint8_t outputStrength;  // the vibration's strength (0x20F770)
  std::uint8_t throttleSignal, brakeSignal;  // the two signals of control scheme 2 (0x20FFA8)
  std::uint8_t tailPadding[1]; // not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

// The pads of the race: the table has one record for each human player (the original indexes four; the race has two).
inline constexpr std::size_t kPadCount = 2;

static_assert(sizeof(Pad) == 56, "the record is its members and a named tail: no padding");

}  // namespace kamata::sim
