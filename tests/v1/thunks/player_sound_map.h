#pragma once
// The field map of the sound record of a player (sim/player_sound_record.h) in the original's block: a table of 0x90-byte records from 0x01E36820, the
// snapshot of the car (0x216920, 0x217420) writing the members after the ratio, all of them every time it runs and read by nothing in the tree (Output). Every
// other member but the surface is written only in some cases and keeps its value from one tick to the next, so it is State; the surface is rebuilt each tick
// (Output). The table is docs/behaviour/fields-player-sound.md.
#include <array>

#include "field_map.h"
#include "record_at.h"
#include "sim/player_sound_record.h"
#include "sim/sim_state.h"

namespace kamata::v1 {

namespace player_sound {
inline constexpr std::uint32_t kTableBase = 0x01E36820, kStride = 0x90;
inline constexpr std::uint32_t kSurface = 0x48, kMarkKind = 0x49, kMarkExtent = 0x4A, kMarkAmount = 0x4C, kStrengthByte = 0x4F, kRatio = 0x50, kPadRequest = 0x4E;
inline constexpr std::uint32_t kAboveThreshold = 0x03, kLevel = 0x04, kRevs = 0x08, kNode = 0x0A, kPreviousNode = 0x0C, kPosition = 0x10, kAngles = 0x20, kVelocity = 0x30,
                               kSpeed = 0x40;
inline constexpr std::uint32_t kFirstComputer = sim::kFirstComputerRecord;  // the table holds the two human players first
constexpr std::uint32_t recordOf(std::uint32_t player) { return kTableBase + kStride * player; }
constexpr std::uint32_t recordOfComputer(std::uint32_t computer) { return recordOf(kFirstComputer + computer); }
}  // namespace player_sound

inline constexpr auto kPlayerSoundMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::PlayerSoundRecord, damp, player_sound::kRatio, State),
    KAMATA_FIELD(sim::PlayerSoundRecord, surface, player_sound::kPadRequest, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, bodyPitch, player_sound::kMarkExtent, State),
    KAMATA_FIELD(sim::PlayerSoundRecord, bodyVolume, player_sound::kMarkAmount, State),
    KAMATA_FIELD(sim::PlayerSoundRecord, wheels, player_sound::kSurface, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, kind, player_sound::kMarkKind, State),
    KAMATA_FIELD(sim::PlayerSoundRecord, mark, player_sound::kStrengthByte, State),
    KAMATA_FIELD(sim::PlayerSoundRecord, engineSet, player_sound::kAboveThreshold, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, level, player_sound::kLevel, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, revs, player_sound::kRevs, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, node, player_sound::kNode, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, previousNode, player_sound::kPreviousNode, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, position, player_sound::kPosition, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, angles, player_sound::kAngles, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, velocity, player_sound::kVelocity, Output),
    KAMATA_FIELD(sim::PlayerSoundRecord, speed, player_sound::kSpeed, Output),
});
static_assert(validMap<player_sound::kStride>(kPlayerSoundMap, sizeof(sim::PlayerSoundRecord), alignof(sim::PlayerSoundRecord)));

using PlayerSoundInFlight = RecordAt<sim::PlayerSoundRecord, kPlayerSoundMap>;

}  // namespace kamata::v1
