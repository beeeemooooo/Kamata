#pragma once
// The listener the camera stored at the end of each tick, from the oracle's sound trace (docs/formats/ORACLE_SOUND.md 6.6): the memory of the cars' sound's entry holds it
// (0x1E37370: the place, 0x1E37390: the direction, 0x1E373A0: the velocity), and the C library generator's state (the record at the pointer 0x3182CC, +0x58). `v1_free_run --listener-from` feeds the run with it where the run has no camera of its own (the
// recording's tree snapshots do not hold the listener, and the viewed car's place is the listener's only from the driver's view: not in the race-start flyover).
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "sim/camera_state.h"
#include "v4/captured_image.h"

namespace kamata::v1 {

// Fails with a message the caller prints; the map is by the game's tick counter.
inline std::string readListenerPoses(const char* path, std::map<std::uint32_t, sim::ListenerPose>& poses, std::map<std::uint32_t, std::uint32_t>& randoms) {
  constexpr std::uint32_t kCarsSound = 0x29F990, kLibraryPointer = 0x3182CC, kLibraryRandState = 0x58, kPlace = 0x1E37370, kDirection = 0x1E37390, kVelocity = 0x1E373A0;
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::string("no sound trace at ") + path;
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto trace = oracle_import::parseOracleSoundTrace(file);
  if (!trace.ok()) return trace.error;
  v4::CapturedImage image;
  const auto vec = [&image](std::uint32_t at) { return core::Vec4{image.real(at), image.real(at + 4), image.real(at + 8), image.real(at + 12)}; };
  for (const oracle_import::OracleSoundTick& tick : trace.value.ticks)
    for (const oracle_import::OracleSoundRecord& record : tick.records)
      if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryState>(&record); entry != nullptr && entry->function == kCarsSound) {
        if (!image.lay(*entry)) return "a region of an entry state lies outside the memory";
        poses[tick.counter] = {vec(kPlace), vec(kDirection), vec(kVelocity)};
        if (const std::uint32_t record = image.word(kLibraryPointer); record != 0 && record + kLibraryRandState + 4 <= v4::CapturedImage::kRamBytes) randoms[tick.counter] = image.word(record + kLibraryRandState);
      }
  return {};
}

}  // namespace kamata::v1
