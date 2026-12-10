#include "assets/sound/reverb_modes.h"

#include <string>
#include <utility>

#include "assets/release.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kRecordBytes = 4 + 2 * kReverbFieldCount;   // a mask word, then the 32 values

std::uint32_t word(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

std::int16_t half(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::int16_t>(static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8));
}

}  // namespace

core::Outcome<ReverbModes> readReverbModes(std::span<const std::uint8_t> file, const SoundRelease& release) {
  using Result = core::Outcome<ReverbModes>;
  const std::string name = std::string(release.driverFile) + ": ";
  if (file.size() != release.driverBytes) return Result::failure(name + "the file has " + std::to_string(file.size()) + " bytes, the release's driver has " + std::to_string(release.driverBytes));
  const std::size_t sizesEnd = std::size_t{release.driverModeSizes} + 4 * kReverbModeCount;
  const std::size_t recordsEnd = std::size_t{release.driverModeRecords} + kRecordBytes * kReverbModeCount;
  if (sizesEnd > file.size() || recordsEnd > file.size()) return Result::failure(name + "the reverb tables lie past the end of the file");
  ReverbModes out;
  out.modes.resize(kReverbModeCount);
  for (std::size_t mode = 0; mode < kReverbModeCount; ++mode) {
    const std::string at = name + "reverb mode " + std::to_string(mode) + ": ";
    ReverbMode& m = out.modes[mode];
    m.workUnits = word(file, release.driverModeSizes + 4 * mode);
    if (m.workUnits != release.driverModeUnits[mode]) return Result::failure(at + "the work area is " + std::to_string(m.workUnits) + " units, the release's driver has " + std::to_string(release.driverModeUnits[mode]));
    const std::size_t record = release.driverModeRecords + kRecordBytes * mode;
    for (std::size_t f = 0; f < kReverbFieldCount; ++f) m.fields[f] = half(file, record + 4 + 2 * f);
    // The two all-pass sizes and the twenty addresses count units inside the work area: one at its size (which wraps to its start, or is a zero delay) or beyond is a table that is not this driver's.
    for (std::size_t f = 0; f < kReverbFieldCount; ++f) {
      const bool inUnits = f < reverb_field::vIir || (f >= reverb_field::mLSame && f < reverb_field::vLIn);
      if (inUnits && static_cast<std::uint16_t>(m.fields[f]) >= m.workUnits) return Result::failure(at + "field " + std::to_string(f) + " is " + std::to_string(static_cast<std::uint16_t>(m.fields[f])) + " units, not inside the work area's " + std::to_string(m.workUnits));
    }
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
