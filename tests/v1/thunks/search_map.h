#pragma once
// The field map of the segment-search record (sim/search_record.h) in the original's block, which the search takes by address and which sits at the
// start of the work record, at +0x280 and at +0xB50. The block is 0x228 bytes; `SearchInFlight` is the record at one address (record_at.h).
#include <array>

#include "field_map.h"
#include "record_at.h"
#include "sim/search_record.h"

namespace kamata::v1 {

namespace search {
inline constexpr std::uint32_t kPoint = 0x90, kSegment = 0xB4, kScale = 0xC0, kNodeAddress = 0x1F0, kNextAddress = 0x1F4, kCrossFirst = 0x20C,
                               kCrossSecond = 0x210, kFound = 0x21C, kNext = 0x220, kSteps = 0x224;
inline constexpr std::uint32_t kBlockBytes = 0x228;
// Where the search record sits in the work record: at its start (0x20AD90), at +0x280 (the view of 0x208308) and at +0xB50 (0x20C358).
inline constexpr std::uint32_t kAtStart = 0, kInView = 0x280, kInWorkRecord = 0xB50;
}  // namespace search

inline constexpr auto kSearchMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SearchRecord, point, search::kPoint, State),
    KAMATA_FIELD(sim::SearchRecord, segment, search::kSegment, State),
    KAMATA_FIELD(sim::SearchRecord, scale, search::kScale, Output),
    KAMATA_FIELD(sim::SearchRecord, nodeRef, search::kNodeAddress, Output),
    KAMATA_FIELD(sim::SearchRecord, nextRef, search::kNextAddress, Output),
    KAMATA_FIELD(sim::SearchRecord, crossFirst, search::kCrossFirst, Output),
    KAMATA_FIELD(sim::SearchRecord, crossSecond, search::kCrossSecond, Output),
    KAMATA_FIELD(sim::SearchRecord, found, search::kFound, Output),
    KAMATA_FIELD(sim::SearchRecord, next, search::kNext, Output),
    KAMATA_FIELD(sim::SearchRecord, steps, search::kSteps, Output),
});
static_assert(validMap<search::kBlockBytes>(kSearchMap, sizeof(sim::SearchRecord), alignof(sim::SearchRecord)));

using SearchInFlight = RecordAt<sim::SearchRecord, kSearchMap>;

}  // namespace kamata::v1
