#pragma once
// What a player's pad says, as the race asks for it (docs/behaviour/fields-pad.md). The pad record holds two button halfwords (the buttons held this
// tick and the ones that went down in it), a block of 16 analog bytes (the layout of a DualShock pad's report: the two sticks, then the pressure of each
// button: assumed from what the steering does with them) and a signed halfword (assumed, a wheel's position). Pure functions of values; the
// stages that fill them from a pad record are in pad_input_stage.h.
//  - 0x20FC80 `padInput`: one reading, named by a number from 1 to 35, of a pad record.
//  - 0x20FDE8 `rescaleAxis`: an analog reading's dead zone and scale to a range of -127 to 127.
//  - 0x20FE78 `padSteering`: the steering value of a player, from the pad's left and right buttons or their pressures.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "sim/pad_record.h"

namespace kamata::sim {

inline constexpr std::uint32_t kPadInputCount = 35;

inline constexpr std::uint16_t kPadLeftButton = 0x8000;   // assumed from the steering: pressed means turn left
inline constexpr std::uint16_t kPadRightButton = 0x2000;
inline constexpr std::uint16_t kPadStartButton = 0x0800;  // the flyover reads it in the pad's presses (0x241370: `andi 0x800`)
inline constexpr std::uint16_t kPadViewButton = 0x0010;   // the replay's view button (0x3683A0, `padInput` 11): the pad's presses with this bit step the replay camera's view (replay_run.cpp)

// The pad of a player: the button halfword that was asked for (held this tick, or went down in it), the analog bytes and the signed halfword.
struct PadReading {
  std::uint16_t buttons;
  std::array<std::uint8_t, kPadAnalogBytes> analog;
  std::int16_t wheel;
};

namespace pad_input_detail {

// The numbers `padInput` is asked for by the steering: the pressure bytes of the right button and the left button.
inline constexpr std::uint32_t kInputRightPressure = 25;
inline constexpr std::uint32_t kInputLeftPressure = 27;

enum class Source : std::uint8_t { ButtonMask, AnalogByte, Wheel };

struct InputSource {
  Source source;
  std::uint16_t value;  // the mask of a button, or the index into the analog bytes
};

// The jump table of 0x20FC80 (35 words at 0x31E570): inputs 1 to 14 are button masks, 15 to 22 the first four analog bytes twice,
// 23 the halfword, and 24 to 35 the other twelve bytes in the order the table lists them.
inline constexpr std::array<InputSource, kPadInputCount> kInputs = {{
    {Source::ButtonMask, 0x100}, {Source::ButtonMask, 0x800}, {Source::ButtonMask, 0x1000}, {Source::ButtonMask, 0x2000},
    {Source::ButtonMask, 0x4000}, {Source::ButtonMask, 0x8000}, {Source::ButtonMask, 0x1}, {Source::ButtonMask, 0x2},
    {Source::ButtonMask, 0x4}, {Source::ButtonMask, 0x8}, {Source::ButtonMask, 0x10}, {Source::ButtonMask, 0x20},
    {Source::ButtonMask, 0x40}, {Source::ButtonMask, 0x80},
    {Source::AnalogByte, 0}, {Source::AnalogByte, 1}, {Source::AnalogByte, 2}, {Source::AnalogByte, 3},
    {Source::AnalogByte, 0}, {Source::AnalogByte, 1}, {Source::AnalogByte, 2}, {Source::AnalogByte, 3},
    {Source::Wheel, 0},
    {Source::AnalogByte, 6}, {Source::AnalogByte, 4}, {Source::AnalogByte, 7}, {Source::AnalogByte, 5},
    {Source::AnalogByte, 14}, {Source::AnalogByte, 15}, {Source::AnalogByte, 12}, {Source::AnalogByte, 13},
    {Source::AnalogByte, 8}, {Source::AnalogByte, 9}, {Source::AnalogByte, 10}, {Source::AnalogByte, 11},
}};

}  // namespace pad_input_detail

// 0x20FC80. `input` is the number from 1 to 35 (a number outside gives 0): a button mask gives the masked bits, an analog byte its
// value, the wheel its signed value.
inline std::int32_t padInput(const PadReading& pad, std::uint32_t input) {
  using namespace pad_input_detail;
  const std::uint32_t at = input - 1u;
  if (!(at < kPadInputCount)) return 0;
  const InputSource& source = kInputs[at];
  switch (source.source) {
    case Source::ButtonMask: return pad.buttons & source.value;
    case Source::AnalogByte: return pad.analog[source.value];
    case Source::Wheel: return pad.wheel;
  }
  return 0;  // every Source is handled above; this keeps the compilers' missing-return warning quiet
}

// 0x20FDE8. A reading `value` against a dead zone up to `lower` and a full scale at `upper`. A reading of 0 or more is clamped to
// `lower` .. `upper` and its distance from `lower` is taken; a negative one is clamped to `-upper` .. `-lower` and `lower` is added
// (the mirror image). A distance that comes out on the wrong side of zero (an `upper` below `lower`) is replaced by `lower` (by `-lower`
// for a negative reading). With `lower < upper` the distance is scaled to 127 times itself over the width, rounded toward zero;
// otherwise it is returned as it is. Integer arithmetic of 32 bits, as the registers wrap.
inline std::int32_t rescaleAxis(std::int32_t value, std::int32_t lower, std::int32_t upper) {
  constexpr std::int32_t kFullScale = 127;
  std::int32_t distance;
  if (value >= 0) {
    distance = value < lower ? lower : value;
    if (upper < distance) distance = upper;
    distance = core::subtractWrapped(distance, lower);
    if (!(-1 < distance)) distance = lower;
  } else {
    const std::int32_t negatedLower = core::subtractWrapped(0, lower);
    const std::int32_t negatedUpper = core::subtractWrapped(0, upper);
    distance = value;
    if (negatedLower < distance) distance = negatedLower;
    if (distance < negatedUpper) distance = negatedUpper;
    distance = core::addWrapped(distance, lower);
    if (!(distance < 1)) distance = negatedLower;
  }
  if (!(lower < upper)) return distance;
  const std::int32_t width = core::subtractWrapped(upper, lower);
  const std::int32_t scaled = core::multiplyWrapped(distance, kFullScale);
  // The width is never 0 here; a width of -1 (the whole signed range) would overflow the division, where the processor gives the
  // dividend back negated.
  return width == -1 ? core::subtractWrapped(0, scaled) : scaled / width;
}

// Half of a reading, rounded toward zero (the processor's add of the sign bit and shift): the pressure of a button against the 255 of
// a full press.
inline std::int32_t halveTowardZero(std::int32_t value) {
  return core::addWrapped(value, static_cast<std::int32_t>(static_cast<std::uint32_t>(value) >> 31)) >> 1;
}

// The dead zone and full scale of one steering sensitivity (a row of the table at 0x2E27E0).
struct AxisRange {
  std::int32_t lower, upper;
};

// 0x20FE78. The steering value of a player from the pad's `reading` (this tick's buttons). Both of the left and right buttons
// together give 0. With `analogMode` 0 the buttons are all-or-nothing (-127 for left, 127 for right). With another mode the pressure
// of the pressed button is halved (left: negated, rounded toward 0, less 1; right: rounded toward 0; none: 0) and rescaled by the
// range of that mode: `rangeOfRow(analogMode - 1)` gives the `AxisRange` of that row of the table, asked only then.
template <class RangeOfRow>
std::int32_t padSteering(const PadReading& reading, std::uint32_t analogMode, RangeOfRow rangeOfRow) {
  using namespace pad_input_detail;
  constexpr std::uint16_t kBothButtons = kPadLeftButton | kPadRightButton;
  if ((reading.buttons & kBothButtons) == kBothButtons) return 0;
  const bool left = (reading.buttons & kPadLeftButton) != 0;
  const bool right = (reading.buttons & kPadRightButton) != 0;
  if (analogMode == 0) return right ? 127 : left ? -127 : 0;
  std::int32_t pressure = 0;
  if (left) pressure = halveTowardZero(core::subtractWrapped(0, padInput(reading, kInputLeftPressure))) - 1;
  if (right) pressure = halveTowardZero(padInput(reading, kInputRightPressure));
  const AxisRange range = rangeOfRow(analogMode - 1u);
  return rescaleAxis(pressure, range.lower, range.upper);
}

}  // namespace kamata::sim
