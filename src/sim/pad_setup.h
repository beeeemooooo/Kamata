#pragma once
// A player's control setup as the game keeps it, one record of 0x5C bytes (docs/behaviour/pads.md 2): five schemes of eight bytes from its start (the
// row of a controller's type, `Pad::scheme`), then the words the analog schemes and the vibration read. The replay file holds the two records as they are
// (docs/formats/REPLAY.md 2.2: a player's choice of buttons is part of what a run needs to play again); `padSetupFromRecord` is the one reader of the layout.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "sim/pad_controls.h"
#include "sim/pad_record.h"

namespace kamata::sim {

inline constexpr std::size_t kPadSetupBytes = 0x5C;

// The two players' setups of a run.
using PadSetups = std::array<PadSetup, kPadCount>;

namespace pad_setup_detail {
inline constexpr std::size_t kVibrationOff = 0x40, kSteeringMode = 0x44, kThrottleRow = 0x45, kBrakeRow = 0x46, kCentre = 0x48, kSteerLower = 0x4A,
                             kThrottleLower = 0x4B, kBrakeLower = 0x4C, kSteerUpper = 0x4D, kThrottleUpper = 0x4E, kBrakeUpper = 0x4F, kWheelUpperRow = 0x54,
                             kWheelLowerRow = 0x58;

inline std::uint32_t word(std::span<const std::uint8_t, kPadSetupBytes> record, std::size_t at) {
  return std::uint32_t{record[at]} | std::uint32_t{record[at + 1]} << 8 | std::uint32_t{record[at + 2]} << 16 | std::uint32_t{record[at + 3]} << 24;
}
}  // namespace pad_setup_detail

inline PadSetup padSetupFromRecord(std::span<const std::uint8_t, kPadSetupBytes> record) {
  using namespace pad_setup_detail;
  PadSetup setup{};
  for (std::size_t scheme = 0; scheme < kPadSchemes; ++scheme)
    for (std::size_t i = 0; i < kSchemeBytes; ++i) setup.schemes[scheme][i] = record[kSchemeBytes * scheme + i];
  setup.vibrationOff = word(record, kVibrationOff);
  setup.steeringMode = record[kSteeringMode];
  setup.throttleRow = record[kThrottleRow];
  setup.brakeRow = record[kBrakeRow];
  setup.centre = record[kCentre];
  setup.steerLower = record[kSteerLower];
  setup.throttleLower = record[kThrottleLower];
  setup.brakeLower = record[kBrakeLower];
  setup.steerUpper = record[kSteerUpper];
  setup.throttleUpper = record[kThrottleUpper];
  setup.brakeUpper = record[kBrakeUpper];
  setup.wheelUpperRow = word(record, kWheelUpperRow);
  setup.wheelLowerRow = word(record, kWheelLowerRow);
  return setup;
}

inline void putSetupWord(std::span<std::uint8_t, kPadSetupBytes> record, std::size_t at, std::uint32_t value) {
  for (std::size_t i = 0; i < 4; ++i) record[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// The writer of `padSetupFromRecord`'s layout: one player's 0x5C-byte record.
inline std::array<std::uint8_t, kPadSetupBytes> padSetupToRecord(const PadSetup& setup) {
  using namespace pad_setup_detail;
  std::array<std::uint8_t, kPadSetupBytes> record{};
  for (std::size_t scheme = 0; scheme < kPadSchemes; ++scheme)
    for (std::size_t i = 0; i < kSchemeBytes; ++i) record[kSchemeBytes * scheme + i] = setup.schemes[scheme][i];
  putSetupWord(record, kVibrationOff, setup.vibrationOff);
  record[kSteeringMode] = setup.steeringMode;
  record[kThrottleRow] = setup.throttleRow;
  record[kBrakeRow] = setup.brakeRow;
  record[kCentre] = setup.centre;
  record[kSteerLower] = setup.steerLower;
  record[kThrottleLower] = setup.throttleLower;
  record[kBrakeLower] = setup.brakeLower;
  record[kSteerUpper] = setup.steerUpper;
  record[kThrottleUpper] = setup.throttleUpper;
  record[kBrakeUpper] = setup.brakeUpper;
  putSetupWord(record, kWheelUpperRow, setup.wheelUpperRow);
  putSetupWord(record, kWheelLowerRow, setup.wheelLowerRow);
  return record;
}

// The two records of a replay's `controls` block, written one after the other: the inverse of `padSetupsFromRecords`.
inline std::vector<std::uint8_t> padSetupsToRecords(const PadSetups& setups) {
  std::vector<std::uint8_t> block;
  block.reserve(kPadSetupBytes * setups.size());
  for (const PadSetup& setup : setups) {
    const auto record = padSetupToRecord(setup);
    block.insert(block.end(), record.begin(), record.end());
  }
  return block;
}

// The two records of a replay's `controls` block, one after the other; nullopt when the block is not exactly two records.
inline std::optional<PadSetups> padSetupsFromRecords(std::span<const std::uint8_t> block) {
  if (block.size() != kPadSetupBytes * kPadCount) return std::nullopt;
  PadSetups setups{};
  for (std::size_t p = 0; p < kPadCount; ++p) setups[p] = padSetupFromRecord(block.subspan(kPadSetupBytes * p).first<kPadSetupBytes>());
  return setups;
}

}  // namespace kamata::sim
