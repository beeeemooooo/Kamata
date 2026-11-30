#pragma once
// The field maps of the room record (0x20BDC8) and the road record (0x20E300, and the cell search 0x20A270) of sim/road_record.h in the original's block. The room record is
// 0xA0 bytes and sits at +0x230 of the road record; the road record is 0x2D0 bytes and is passed by address (the start of the work record,
// +0x280 of it, or the record a car-like function builds). Both are read through `RecordAt` (record_at.h).
#include <array>
#include <cstddef>

#include "field_map.h"
#include "record_at.h"
#include "sim/road_record.h"

namespace kamata::v1 {

namespace road {
inline constexpr std::uint32_t kRoomBytes = 0xA0;
inline constexpr std::uint32_t kRoomInRoad = 0x230;
inline constexpr std::uint32_t kRoadBytes = kRoomInRoad + kRoomBytes;
}  // namespace road

inline constexpr auto kRoomMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::RoomRecord, turn, 0x00, Output),
    KAMATA_FIELD(sim::RoomRecord, difference, 0x40, Output),
    KAMATA_FIELD(sim::RoomRecord, start, 0x50, Output),
    KAMATA_FIELD(sim::RoomRecord, local, 0x60, Output),
    KAMATA_FIELD(sim::RoomRecord, point, 0x70, State),
    KAMATA_FIELD(sim::RoomRecord, segment, 0x80, State),
    KAMATA_FIELD(sim::RoomRecord, localX, 0x84, Output),
    KAMATA_FIELD(sim::RoomRecord, localZ, 0x88, Output),
    KAMATA_FIELD(sim::RoomRecord, fraction, 0x8C, Output),
    KAMATA_FIELD(sim::RoomRecord, acrossOverWidth, 0x90, Output),
    KAMATA_FIELD(sim::RoomRecord, acrossOverRoom, 0x94, Output),
    KAMATA_FIELD(sim::RoomRecord, alongFromStart, 0x98, Output),
    KAMATA_FIELD(sim::RoomRecord, room, 0x9C, Output),
});
static_assert(validMap<road::kRoomBytes>(kRoomMap, sizeof(sim::RoomRecord), alignof(sim::RoomRecord)));

inline constexpr auto kRoadOwnMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::RoadRecord, view, 0x00, State),
    KAMATA_FIELD(sim::RoadRecord, surfaceNormal, 0x40, State),
    KAMATA_FIELD(sim::RoadRecord, direction, 0xA0, State),
    KAMATA_FIELD(sim::RoadRecord, segmentIn, 0xB0, State),
    KAMATA_FIELD(sim::RoadRecord, surface, 0xBC, State),
    KAMATA_FIELD(sim::RoadRecord, laneStart, 0xE0, Output),
    KAMATA_FIELD(sim::RoadRecord, laneEnd, 0xF0, Output),
    KAMATA_FIELD(sim::RoadRecord, laneFarStart, 0x100, Output),
    KAMATA_FIELD(sim::RoadRecord, laneFarEnd, 0x110, Output),
    KAMATA_FIELD(sim::RoadRecord, seenStart, 0x120, Output),
    KAMATA_FIELD(sim::RoadRecord, seenEnd, 0x130, Output),
    KAMATA_FIELD(sim::RoadRecord, seenFarStart, 0x140, Output),
    KAMATA_FIELD(sim::RoadRecord, seenFarEnd, 0x150, Output),
    KAMATA_FIELD(sim::RoadRecord, secondEdge, 0x1A0, Output),
    KAMATA_FIELD(sim::RoadRecord, firstEdge, 0x1B0, Output),
    KAMATA_FIELD(sim::RoadRecord, laneNormal, 0x1D0, Output),
    KAMATA_FIELD(sim::RoadRecord, endSide, 0x1E0, Output),
    KAMATA_FIELD(sim::RoadRecord, segmentCopy, 0x1F8, Output),
    KAMATA_FIELD(sim::RoadRecord, segmentAfter, 0x1FC, Output),
});
// What only the cell search (0x20A270) uses. Its only caller in the generated code is 0x20ACE8, which runs it at the start of the work record
// (0x70000000); the scratch table has no rows over +0x3E0..0x41F or +0x480, where the record at +0x280 would put these.
inline constexpr auto kRoadCellMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::RoadRecord, laneStartOffsets, 0x160, Output),
    KAMATA_FIELD(sim::RoadRecord, laneEndOffsets, 0x170, Output),
    KAMATA_FIELD(sim::RoadRecord, laneFarStartOffsets, 0x180, Output),
    KAMATA_FIELD(sim::RoadRecord, laneFarEndOffsets, 0x190, Output),
    KAMATA_FIELD(sim::RoadRecord, cellNode, 0x200, Output),
});
// The room record inside the road record, as a sub-record ("room") at +0x230.
inline constexpr auto kRoadRoomMap = repeatMap<1>(kRoomMap, road::kRoomInRoad, 0, offsetof(sim::RoadRecord, room), 0, "room");
// The road lookup's fields (0x20E300: at the start of the work record and at +0x280), and the whole record with the cell search's.
inline constexpr auto kRoadLookupMap = concatMaps(kRoadOwnMap, kRoadRoomMap);
inline constexpr auto kRoadMap = concatMaps(kRoadOwnMap, kRoadCellMap, kRoadRoomMap);
static_assert(validMap<road::kRoadBytes>(kRoadMap, sizeof(sim::RoadRecord), alignof(sim::RoadRecord)));

using RoomInFlight = RecordAt<sim::RoomRecord, kRoomMap>;
// The road lookup (0x20E300 and its callers 0x20AD40, 0x20AD90) works on the lookup's map, at the start of the work record and at +0x280; the cell search
// (0x20A270) on the whole map, at the start only: each is the map that records_test nests in the scratch rows at that place.
using RoadLookupInFlight = RecordAt<sim::RoadRecord, kRoadLookupMap>;
using RoadInFlight = RecordAt<sim::RoadRecord, kRoadMap>;

}  // namespace kamata::v1
