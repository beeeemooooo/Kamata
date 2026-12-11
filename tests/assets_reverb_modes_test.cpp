// The sound driver's reverb tables (assets/sound/reverb_modes.h) over made-up bytes: ten work-area sizes and ten records laid out as the release row says, and the refusals (a file of another
// size, a size that is not the release's, a delay or an address past the work area, a table past the end).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/release.h"
#include "assets/sound/reverb_modes.h"
#include "check.h"

int g_failures = 0;

namespace {

using namespace kamata::assets;

constexpr std::uint32_t kSizes = 0x40, kRecords = 0x80, kBytes = 0x400;

SoundRelease release() {
  SoundRelease r;
  r.driverFile = "MADE.IRX";
  r.driverBytes = kBytes;
  r.driverModeSizes = kSizes;
  r.driverModeRecords = kRecords;
  r.driverModeUnits = {2, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xA0, 0xB0, 0xC0};
  return r;
}

void put32(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}
void put16(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint16_t value) {
  bytes[at] = static_cast<std::uint8_t>(value);
  bytes[at + 1] = static_cast<std::uint8_t>(value >> 8);
}

// The tables of `release()`: every record has the mask 7, units of 1 or 2 for the sizes and addresses (inside the smallest work area) and `0x8000 + f` for the volumes.
std::vector<std::uint8_t> file() {
  const SoundRelease r = release();
  std::vector<std::uint8_t> bytes(kBytes, 0xAB);   // the rest of the file is not the tables
  for (std::size_t m = 0; m < kReverbModeCount; ++m) {
    put32(bytes, kSizes + 4 * m, r.driverModeUnits[m]);
    put32(bytes, kRecords + 0x44 * m, 7);
    for (std::size_t f = 0; f < kReverbFieldCount; ++f) {
      const bool inUnits = f < reverb_field::vIir || (f >= reverb_field::mLSame && f < reverb_field::vLIn);
      put16(bytes, kRecords + 0x44 * m + 4 + 2 * f, static_cast<std::uint16_t>(inUnits ? (f & 1) : 0x8000 + f));
    }
  }
  return bytes;
}

bool refusedWith(const std::vector<std::uint8_t>& bytes, const std::string& words) {
  const auto result = readReverbModes(bytes, release());
  return !result.ok() && result.error.find(words) != std::string::npos;
}

void readsTheTablesInTheDriversOrder() {
  const auto result = readReverbModes(file(), release());
  CHECK(result.ok());
  if (!result.ok()) return;
  CHECK(result.value.modes.size() == kReverbModeCount && !result.value.empty());
  CHECK(result.value.modes[0].workUnits == 2 && result.value.modes[9].workUnits == 0xC0);
  const ReverbMode& three = result.value.modes[3];
  CHECK(three.fields[reverb_field::dApf1] == 0 && three.fields[reverb_field::dApf2] == 1 && three.fields[reverb_field::mLSame] == 0 && three.fields[reverb_field::mRSame] == 1);
  CHECK(three.fields[reverb_field::vIir] == static_cast<std::int16_t>(0x8000 + reverb_field::vIir));   // a volume is signed: 0x8002 is negative
  CHECK(three.fields[reverb_field::vRIn] == static_cast<std::int16_t>(0x8000 + reverb_field::vRIn));
  CHECK(readReverbModes({}, release()).value.empty());
}

void refusesWhatIsNotTheReleasesDriver() {
  std::vector<std::uint8_t> shorter = file();
  shorter.pop_back();
  CHECK(refusedWith(shorter, "bytes"));
  std::vector<std::uint8_t> size = file();
  put32(size, kSizes + 4 * 4, 0x71);
  CHECK(refusedWith(size, "reverb mode 4: the work area is 113 units"));
  std::vector<std::uint8_t> delay = file();
  put16(delay, kRecords + 0x44 * 5 + 4 + 2 * reverb_field::dApf2, 0x80);   // mode 5's size itself: it would wrap to the start (a zero delay for an all-pass)
  CHECK(refusedWith(delay, "reverb mode 5: field 1"));
  std::vector<std::uint8_t> address = file();
  put16(address, kRecords + 0x44 * 9 + 4 + 2 * reverb_field::mRApf2, 0xC1);   // one past mode 9's 0xC0
  CHECK(refusedWith(address, "reverb mode 9: field 29"));
  std::vector<std::uint8_t> atSize = file();
  put16(atSize, kRecords + 0x44 * 9 + 4 + 2 * reverb_field::mRApf2, 0xC0);
  CHECK(refusedWith(atSize, "reverb mode 9: field 29"));
  std::vector<std::uint8_t> inside = file();
  put16(inside, kRecords + 0x44 * 9 + 4 + 2 * reverb_field::mRApf2, 0xBF);
  CHECK(readReverbModes(inside, release()).ok());
  // The volumes are not addresses: any value goes.
  std::vector<std::uint8_t> volume = file();
  put16(volume, kRecords + 0x44 * 9 + 4 + 2 * reverb_field::vLIn, 0xFFFF);
  CHECK(readReverbModes(volume, release()).ok());
  SoundRelease past = release();
  past.driverModeRecords = kBytes - 0x40;
  CHECK(!readReverbModes(file(), past).ok());
}

}  // namespace

int main() {
  readsTheTablesInTheDriversOrder();
  refusesWhatIsNotTheReleasesDriver();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets reverb modes: all checks passed\n");
  return 0;
}
