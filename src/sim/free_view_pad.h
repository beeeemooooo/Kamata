#pragma once
// The pad as the replay's two free views read it (view 2, free_view_car.h, the game's 0x201028; view 3, free_view_track.h, 0x21EFA8): player 0's controller type, held buttons, analog bytes and wheel, and the one
// way both views tell the control schemes apart and read the wheel and the stick. Each view keeps its own arithmetic after the reading (view 2 divides by 127, view 3 multiplies by 1/128): only what the
// two read in the same way is here.
#include <cstddef>
#include <cstdint>

#include "sim/pad_input.h"

namespace kamata::sim {

// The pad words the free views read, for player 0.
struct FreeViewPad {
  std::uint32_t scheme = 0;        // 0x368394: the controller's type (0 and 1 and above 4: digital buttons, 2 analog, 3 and 4 wheels)
  PadReading reading{};            // 0x36839C (held buttons), 0x3683A8 (the analog bytes), 0x3683F6 (the wheel)
  std::uint8_t centre = 0, lower = 0, upper = 0;   // 0x1DBFB38 bytes 0, 2 and 5: the wheel's rest position and dead zone and full scale
  std::int16_t axis = 0;           // 0x3683FE: scheme 4's reading
  bool unmodelledAxis = false;     // ours: the caller cannot give `axis` (the simulation's pad record does not keep the word): the stage's caller refuses scheme 4 then (`stepDemoCameraStage`)
};

// The control schemes the two views tell apart (`FreeViewPad::scheme`).
enum class FreeViewScheme : std::uint8_t {
  Digital,   // 0, 1 and every value above 4: the held rise and fall buttons
  Stick,     // 2: the analog pad: the stick's pressure turns the view while a button is held
  Wheel,     // 3: a wheel: its position gives the rate
  Axis,      // 4: the other wheel: its axis word gives the rate
};

namespace free_view_pad_detail {

inline constexpr std::uint32_t kSchemeStick = 2, kSchemeWheel = 3, kSchemeAxis = 4;   // the controller types with a branch of their own

// The held buttons that turn the view up and down in the digital and stick schemes (bits of the held halfword; the same masks as `padInput`'s inputs 9 and 10).
inline constexpr std::uint16_t kRiseButton = 4;
inline constexpr std::uint16_t kFallButton = 8;
// The number 0x20FC80 is asked for the wheel's position (`padInput` input 0x13: an analog byte by its table; the wheel scheme's reading is made from it and the rest position in `FreeViewPad::centre`).
inline constexpr std::uint32_t kWheelInput = 0x13;
// The analog bytes whose pressure scales the stick's turn while the rise and the fall buttons are held (bytes 12 and 13 of the pad's report, after the sticks: assumed the pressure of those two buttons).
inline constexpr std::size_t kRisePressure = 12;
inline constexpr std::size_t kFallPressure = 13;
// The stick's pressure is brought to -127 .. 127 by `rescaleAxis` with this dead zone and this full scale (0x20FDE8).
inline constexpr std::int32_t kStickDeadZone = 0x20;
inline constexpr std::int32_t kStickFullScale = 0x7F;

}  // namespace free_view_pad_detail

inline FreeViewScheme schemeOf(const FreeViewPad& pad) {
  using namespace free_view_pad_detail;
  if (pad.scheme == kSchemeStick) return FreeViewScheme::Stick;
  if (pad.scheme == kSchemeWheel) return FreeViewScheme::Wheel;
  if (pad.scheme == kSchemeAxis) return FreeViewScheme::Axis;
  return FreeViewScheme::Digital;
}

// The wheel's position (against its rest position and the setup's dead zone and full scale), -127 .. 127.
inline std::int32_t wheelReading(const FreeViewPad& pad) {
  return rescaleAxis(padInput(pad.reading, free_view_pad_detail::kWheelInput) - static_cast<std::int32_t>(pad.centre), pad.lower, pad.upper);
}

// The pressure of the analog byte `index` (`kRisePressure` or `kFallPressure` of `free_view_pad_detail`), -127 .. 127.
inline std::int32_t stickPressure(const FreeViewPad& pad, std::size_t index) {
  return rescaleAxis(pad.reading.analog[index], free_view_pad_detail::kStickDeadZone, free_view_pad_detail::kStickFullScale);
}

}  // namespace kamata::sim
