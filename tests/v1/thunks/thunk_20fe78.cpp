#include "pad_map.h"
#include "sim/pad_input_stage.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::padSteeringOf on the pad record of player a0 (pad_map.h), returned in v0. The analog mode is the byte at +0x44 of the player's record of 0x5C
// bytes at 0x01DBFAF0 (0 digital, otherwise the 1-based row of the table of ranges at 0x2E27E0, two words a row: lower and upper; the stage takes
// the mode off by one).
void thunk_20fe78(Call& call) {
  constexpr std::uint32_t kModeRecords = 0x01DBFAF0u;
  constexpr std::uint32_t kModeStride = 0x5C;
  constexpr std::uint32_t kModeByte = 0x44;
  constexpr std::uint32_t kRanges = 0x2E27E0u;
  const std::uint32_t player = call.argument(0);
  PadInFlight pad(call, pad::recordOf(player));
  const std::uint32_t mode = call.readU8(kModeRecords + kModeStride * player + kModeByte);
  const auto rangeOfRow = [&call](std::uint32_t row) {
    const std::uint32_t at = kRanges + 8u * row;
    return sim::AxisRange{call.readS32(at), call.readS32(at + 4)};
  };
  call.setResult(sim::padSteeringOf(pad.record(), mode, rangeOfRow));
}

}  // namespace kamata::v1
