#pragma once
// The reverb modes of the game's sound driver (docs/formats/SOUND_DRIVER.md): RSPU2DRV.IRX keeps ten work-area sizes and ten records of 32 register values, one for each reverb mode the driver
// can set; the game sets mode 2 on the first half of its voices and mode 3 on the second (0x295AF8) and never another. The values are the console's reverb registers, in the order of the
// registers (field 0 is the first all-pass's size, field 31 the right input's volume).
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

struct SoundRelease;

inline constexpr std::size_t kReverbModeCount = 10;
inline constexpr std::size_t kReverbFieldCount = 32;

// The fields of a mode, in the driver's order. The all-pass sizes (`dApf1`, `dApf2`), the `d*` and the `m*` addresses are in units of 8 bytes (four 16-bit samples); the `v*` are signed 16-bit volumes
// (0x7FFF is nearly 1.0, -0x8000 is -1.0).
namespace reverb_field {
enum : std::size_t {
  dApf1, dApf2, vIir, vComb1, vComb2, vComb3, vComb4, vWall, vApf1, vApf2,
  mLSame, mRSame, mLComb1, mRComb1, mLComb2, mRComb2, dLSame, dRSame,
  mLDiff, mRDiff, mLComb3, mRComb3, mLComb4, mRComb4, dLDiff, dRDiff,
  mLApf1, mRApf1, mLApf2, mRApf2, vLIn, vRIn,
};
}  // namespace reverb_field

struct ReverbMode {
  std::uint32_t workUnits = 0;   // the work area's size in units of 8 bytes
  std::array<std::int16_t, kReverbFieldCount> fields{};
};

// The driver's modes, or none (a made-up sound without the driver: the mixer then has no reverb to set).
struct ReverbModes {
  std::vector<ReverbMode> modes;
  bool empty() const { return modes.empty(); }
};

// The modes of the driver file `file` as `release.sound` says it is laid out. Fails, saying what differs, for a file of another size, sizes that are not the release's, and a mode with a
// delay or an address beyond its work area.
core::Outcome<ReverbModes> readReverbModes(std::span<const std::uint8_t> file, const SoundRelease& release);

}  // namespace kamata::assets
