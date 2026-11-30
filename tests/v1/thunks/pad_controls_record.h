#pragma once
// The records of the head of 0x20FFA8 (sim/pad_controls.h) in guest memory. The pad record is the one of pad_fields.h: +0xC the
// kind, +0x10 the connection, +0x14 the scheme; it also keeps the two signals of scheme 2 at +0x8C and +0x8D. The setup record is 0x5C
// bytes a player at 0x01DBFAF0: five schemes of eight bytes from its start, +0x44 the steering mode, +0x45 and +0x46 the rows of the
// pressure table of the throttle and the brake, +0x48 the steering stick's centre, +0x4A and +0x4D the steering's range, +0x4B and +0x4E
// the throttle's, +0x4C and +0x4F the brake's, and the words +0x54 and +0x58 the entries of the two tables of the wheel's range. The
// tables of ranges are in the game's data: rows of two words (lower, upper) at 0x2E27C8 for the pressures and at 0x2E27E0 for the
// steering, the words at 0x2E27F8 (the wheel's upper) and at 0x2E2810 (its lower). Per player: the pad word at gp - 0x5930 + 2 p, the
// extra bytes at gp - 0x5918 + 2 p, the live pad word at gp - 0x5914 + 2 p, the throttle flags at 0x01DC0B7C + 2 p (held) and
// 0x01DC0B80 + 2 p (pressed). The pads are held while the word at 0x01DC0150 is not zero.
#include "pad_fields.h"
#include "pad_map.h"
#include "sim/pad_input_stage.h"
#include "sim/pad_controls.h"
#include "sim/pad_setup.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kSetupBase = 0x01DBFAF0;
inline constexpr std::uint32_t kSetupStride = sim::kPadSetupBytes;
inline constexpr std::uint32_t kPadsHeld = 0x01DC0150;
inline constexpr std::uint32_t kThrottleHeld = 0x01DC0B7C;
inline constexpr std::uint32_t kThrottlePressed = 0x01DC0B80;

// The device of a player from the pad record, read through its map (pad_map.h).
inline sim::PadDevice padDeviceOf(const sim::Pad& pad) {
  return {pad.connection, pad.kind, pad.scheme, sim::padReadingOf(pad, false), sim::padReadingOf(pad, true)};
}

inline sim::PadSetup readPadSetup(Call& call, std::uint32_t player) {
  std::array<std::uint8_t, sim::kPadSetupBytes> record;
  for (std::uint32_t i = 0; i < sim::kPadSetupBytes; ++i) record[i] = call.readU8(kSetupBase + kSetupStride * player + i);
  return sim::padSetupFromRecord(record);
}

// The tables of ranges, read when a scheme asks for an entry.
struct PadTables {
  Call& call;

  sim::AxisRange row(std::uint32_t base, std::uint32_t entry) const {
    const std::uint32_t at = base + 8u * entry;
    return {call.readS32(at), call.readS32(at + 4)};
  }
  sim::AxisRange pressure(std::uint32_t pressureRow) const { return row(0x2E27C8, pressureRow); }
  sim::AxisRange steering(std::uint32_t steeringRow) const { return row(0x2E27E0, steeringRow); }
  std::int32_t wheelUpper(std::uint32_t index) const { return call.readS32(0x2E27F8 + 4u * index); }
  std::int32_t wheelLower(std::uint32_t index) const { return call.readS32(0x2E2810 + 4u * index); }
};

}  // namespace kamata::v1
