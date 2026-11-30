#pragma once
// The segment search of 0x20E8F0 (sim/segment_stage.h, the record in search_map.h) on guest memory: the glue of the thunk of 0x20E8F0 and of the
// thunk of 0x20AD90, which runs the search on its search record in flight. A point in no segment ends the original in a loop that never ends; the
// helpers trap and return nothing, as they do for a course without nodes (the original breaks).
#include <optional>

#include "course_globals.h"
#include "search_map.h"
#include "segment_record.h"
#include "sim/segment_stage.h"

namespace kamata::v1 {

// The search on a record the caller holds (read from guest memory, stored back by the caller).
inline std::optional<std::int32_t> runSegmentSearch(Call& call, sim::SearchRecord& record) {
  const std::int32_t count = globals::nodeCount(call);
  if (count == 0) {
    call.trap("break 7: the course has no nodes");
    return std::nullopt;
  }
  const std::optional<std::int32_t> found = sim::stepSegmentSearch(
      record, globals::searchConstants(call), count, [&](std::int32_t index) { return readSearchNode(call, index); },
      [&](std::int32_t index) { return segmentStartAddress(call, static_cast<std::uint32_t>(index)); });
  if (!found) call.trap("segment search: the point is in no segment");
  return found;
}

// The search on the record at `record` in guest memory.
inline std::optional<std::int32_t> searchSegmentOf(Call& call, std::uint32_t record) {
  SearchInFlight in(call, record);
  const std::optional<std::int32_t> found = runSegmentSearch(call, in.record());
  if (found) in.flush();
  return found;
}

}  // namespace kamata::v1
