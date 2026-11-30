#pragma once
// The field map of the status record of a player (sim/player_status_record.h) in the original's block, a table of 0x2C-byte records (the base and the
// offsets are player_status_fields.h's). Mapped: the members 0x203DF0 touches, the catch-up flag at +4 (0x205E90 writes it, 0x2289F8 reads it) and the slot words at +8 to
// +0x24 that 0x2289F8 steps; the table is docs/behaviour/fields-player-status.md.
#include <array>

#include "car_map.h"
#include "field_map.h"
#include "player_status_fields.h"
#include "record_at.h"
#include "sim/player_status_record.h"

namespace kamata::v1 {

inline constexpr auto kPlayerStatusMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::PlayerStatus, ramp, player_status::kRamp, State),
    KAMATA_FIELD(sim::PlayerStatus, index, player_status::kIndex, External),
    KAMATA_FIELD(sim::PlayerStatus, following, player_status::kFollowing, State),
    KAMATA_FIELD(sim::PlayerStatus, levelFlag, player_status::kLevelFlag, State),
    KAMATA_FIELD(sim::PlayerStatus, bitFlag, player_status::kBitFlag, State),
    KAMATA_FIELD(sim::PlayerStatus, catchUp, player_status::kCatchUpFlag, State),
    KAMATA_FIELD(sim::PlayerStatus, slotFirst, player_status::kSlotFirst, State),
    KAMATA_FIELD(sim::PlayerStatus, slotSecond, player_status::kSlotSecond, State),
    KAMATA_FIELD(sim::PlayerStatus, slotSixth, player_status::kSlotSixth, State),
    KAMATA_FIELD(sim::PlayerStatus, slotCounter, player_status::kSlotCounter, State),
    KAMATA_FIELD(sim::PlayerStatus, slotThird, player_status::kSlotThird, State),
    KAMATA_FIELD(sim::PlayerStatus, slotFourth, player_status::kSlotFourth, State),
    KAMATA_FIELD(sim::PlayerStatus, slotFifth, player_status::kSlotFifth, State),
    KAMATA_FIELD(sim::PlayerStatus, slotAmount, player_status::kSlotAmount, State),
});
static_assert(validMap<player_status::kStride>(kPlayerStatusMap, sizeof(sim::PlayerStatus), alignof(sim::PlayerStatus)));

using PlayerStatusInFlight = RecordAt<sim::PlayerStatus, kPlayerStatusMap>;

// The status record of `player` for a stage that also holds the car at `carAddress`: the two blocks must not share a byte (simstate.md 7.5). The
// original does not check `player` against the table's 16 records, nor does this.
inline PlayerStatusInFlight statusOf(Call& call, std::uint32_t player, std::uint32_t carAddress) {
  if (rangesOverlap(carAddress, kCarBlockBytes, player_status::recordOf(player), player_status::kStride))
    call.trap("the car and its status record overlap: a stage would see two copies of the same bytes");
  return PlayerStatusInFlight(call, player_status::recordOf(player));
}

}  // namespace kamata::v1
