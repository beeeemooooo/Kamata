#pragma once
// Modes 2 and 3 of the game's sound driver as they are on the owner's disc (docs/formats/SOUND_DRIVER.md 3): the two reverb modes the game sets. The disc test compares the file's against these; the
// disc-free reverb test runs the engine over them.
#include <array>
#include <cstdint>

#include "assets/sound/reverb_modes.h"

namespace kamata::test {

inline constexpr std::array<std::uint16_t, assets::kReverbFieldCount> kDriverModeTwo = {
    0x0033, 0x0025, 0x70f0, 0x4fa8, 0xbce0, 0x4410, 0xc0f0, 0x9c00, 0x5280, 0x4ec0, 0x03e4, 0x031b, 0x03a4, 0x02af, 0x0372, 0x0266,
    0x031c, 0x025d, 0x025c, 0x018e, 0x022f, 0x0135, 0x01d2, 0x00b7, 0x018f, 0x00b5, 0x00b4, 0x0080, 0x004c, 0x0026, 0x8000, 0x8000};
inline constexpr std::array<std::uint16_t, assets::kReverbFieldCount> kDriverModeThree = {
    0x00b1, 0x007f, 0x70f0, 0x4fa8, 0xbce0, 0x4510, 0xbef0, 0xb4c0, 0x5280, 0x4ec0, 0x0904, 0x076b, 0x0824, 0x065f, 0x07a2, 0x0616,
    0x076c, 0x05ed, 0x05ec, 0x042e, 0x050f, 0x0305, 0x0462, 0x02b7, 0x042f, 0x0265, 0x0264, 0x01b2, 0x0100, 0x0080, 0x8000, 0x8000};
inline constexpr std::uint32_t kDriverModeTwoUnits = 0x3E8, kDriverModeThreeUnits = 0x908;

inline assets::ReverbMode driverMode(std::uint32_t units, const std::array<std::uint16_t, assets::kReverbFieldCount>& fields) {
  assets::ReverbMode mode;
  mode.workUnits = units;
  for (std::size_t f = 0; f < fields.size(); ++f) mode.fields[f] = static_cast<std::int16_t>(fields[f]);
  return mode;
}

}  // namespace kamata::test
