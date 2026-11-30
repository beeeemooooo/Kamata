#pragma once
// The field map of the record the contact with the course edge works on in the work record: the segment-frame record at +0x880 (sim/segment_frame_record.h,
// made by 0x20B4F8, block 0x150 bytes). `FrameInFlight` is the record at one address, in flight (simstate.md 7.1, 7.3). The contact's own lanes from +0x9D0 (the
// normal, the push, the angles and the turns) are not a record of the port: nothing reads them (behaviour/scratch-census.md).
#include <array>

#include "field_map.h"
#include "record_at.h"
#include "record_io.h"
#include "sim/segment_frame_record.h"

namespace kamata::v1 {

namespace frame {
inline constexpr std::uint32_t kBlockBytes = 0x150;
inline constexpr std::uint32_t kInWorkRecord = 0x880;  // where the segment-frame record sits in the work record
}  // namespace frame

inline constexpr auto kFrameMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SegmentFrameRecord, position, 0x00, State),
    KAMATA_FIELD(sim::SegmentFrameRecord, depthForward, 0x20, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, depthBackward, 0x24, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, segment, 0x28, State),
    KAMATA_FIELD(sim::SegmentFrameRecord, key, 0x2C, State),
    KAMATA_FIELD(sim::SegmentFrameRecord, segmentFound, 0x30, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, segmentNext, 0x34, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, cornerFirst, 0x38, State),
    KAMATA_FIELD(sim::SegmentFrameRecord, cornerSecond, 0x3C, State),
    KAMATA_FIELD(sim::SegmentFrameRecord, point0, 0x40, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, point1, 0x50, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, point2, 0x60, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, point3, 0x70, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, startFirst, 0x80, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, startSecond, 0x90, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, widening, 0xA0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, normalForward, 0xB0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, normalBackward, 0xC0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, firstEdge, 0xD0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, secondEdge, 0xE0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, lastCornerX, 0xF0, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, lastCornerY, 0xF4, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, lastCornerZ, 0xF8, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, fourthLane, 0xFC, External),
    KAMATA_FIELD(sim::SegmentFrameRecord, anchor, 0x100, Output),
    KAMATA_FIELD(sim::SegmentFrameRecord, matrix, 0x110, Output),
});
static_assert(validMap<frame::kBlockBytes>(kFrameMap, sizeof(sim::SegmentFrameRecord), alignof(sim::SegmentFrameRecord)));

using FrameInFlight = RecordAt<sim::SegmentFrameRecord, kFrameMap>;

}  // namespace kamata::v1
