#pragma once
// The field map of the second record of a player (sim/player_second_record.h) in the original's block: a table of two 0x70-byte records from
// 0x01E37360 (the sparks' trigger reads the spot at its start, the player's sound writes the lift and the restart byte from +0x50). Only the members
// some function of the tree reads or writes are mapped; the table is docs/behaviour/fields-player-second.md.
#include <array>

#include "field_map.h"
#include "record_at.h"
#include "sim/player_second_record.h"

namespace kamata::v1 {

namespace player_second {
inline constexpr std::uint32_t kTableBase = 0x01E37360, kStride = 0x70;
inline constexpr std::uint32_t kSpotInUse = 0x00, kLift = 0x50, kSpotNode = 0x54, kRestart = 0x58;
constexpr std::uint32_t recordOf(std::uint32_t player) { return kTableBase + kStride * player; }
}  // namespace player_second

inline constexpr auto kPlayerSecondMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::PlayerSecondRecord, lift, player_second::kLift, Output),
    KAMATA_FIELD(sim::PlayerSecondRecord, listenerNode, player_second::kSpotNode, External),
    KAMATA_FIELD(sim::PlayerSecondRecord, listenerSet, player_second::kSpotInUse, External),
    KAMATA_FIELD(sim::PlayerSecondRecord, restart, player_second::kRestart, State),
});
static_assert(validMap<player_second::kStride>(kPlayerSecondMap, sizeof(sim::PlayerSecondRecord), alignof(sim::PlayerSecondRecord)));

using PlayerSecondInFlight = RecordAt<sim::PlayerSecondRecord, kPlayerSecondMap>;

}  // namespace kamata::v1
