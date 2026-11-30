#pragma once
// 0x20E8F0 and 0x20C358 over the records: the search for the segment a point is in (segment_search.h has the arithmetic), and what a car makes of
// the segment the search found (segment_change.h). The records are the search record (search_record.h) and the car; their fields are named in
// docs/behaviour/car-fields.tsv.
#include <cstdint>
#include <optional>

#include "sim/car_record.h"
#include "sim/search_record.h"
#include "sim/segment_change.h"
#include "sim/segment_search.h"

namespace kamata::sim {


// Searches from `record.segment` for the segment `record.point` is in and leaves the answer in the record. `nodeAt(index)` reads a course node and
// `nodeRefOf(index)` gives the ref of one. Nothing is written, and nothing is returned, when the point is in no segment (the original
// then loops for ever).
template <class NodeAt, class NodeRefOf>
std::optional<std::int32_t> stepSegmentSearch(SearchRecord& record, const SearchConstants& constants, std::int32_t nodeCount, NodeAt nodeAt, NodeRefOf nodeRefOf) {
  const SegmentSearch out = searchSegment(record.segment, nodeCount, record.point, constants.scale, constants.threshold, nodeAt);
  if (!out.found) return std::nullopt;
  record.found = out.node;
  record.next = out.next;
  record.steps = out.steps;
  record.nodeRef = nodeRefOf(out.node);
  record.nextRef = nodeRefOf(out.next);
  record.crossFirst = out.crossFirst;
  record.crossSecond = out.crossSecond;
  record.scale = core::Vec4{constants.scale, 0.0f, 0.0f, 1.0f};
  return out.node;
}

// The course's values the change of segment reads: the number of segments, the direction the course runs, the ring the key laps in.
struct SegmentChangeWorld {
  std::int32_t ringSize;
  bool ascending;
  std::int32_t modulus;
};

// The car's position and segment go to the search record and `search()` runs the search on it (the callee 0x20E8F0, `stepSegmentSearch`: it returns
// the segment found, or nothing when there is none, and the caller's adapter flushes the records before and reads them again after, simstate.md
// 7.3). Then the car's keys are moved by the lengths of the segments it passed (`lengthWord(index)`), its segment is replaced and the one before
// is kept. False, with the car as it was (the search record has the inputs), when the search found none or the segment found is not on the ring
// from the one the car was in. The course's values are read when the stage is entered; the search, a leaf, writes only its record.
template <class LengthWord, class Search>
bool stepCarSegment(Car& car, SearchRecord& search, const SegmentChangeWorld& world, LengthWord lengthWord, Search runSearch) {
  search.point = car.carPosition;
  search.segment = static_cast<std::int32_t>(car.node);
  const std::optional<std::int32_t> segmentFound = runSearch();
  if (!segmentFound) return false;
  const std::int32_t found = *segmentFound;
  const std::int32_t previous = static_cast<std::int32_t>(car.node);
  const std::optional<SegmentChange> change =
      changeSegment({.previous = previous,
                     .found = found,
                     .ringSize = world.ringSize,
                     .ascending = world.ascending,
                     .key = static_cast<std::int32_t>(car.segmentKey),
                     .lastKey = static_cast<std::int32_t>(car.lastKey),
                     .travelled = static_cast<std::int32_t>(car.travelled),
                     .modulus = world.modulus},
                    lengthWord);
  if (!change) return false;
  car.segmentKey = static_cast<std::uint32_t>(change->key);
  car.travelled = static_cast<std::uint32_t>(change->travelled);
  car.lastKey = static_cast<std::uint32_t>(change->lastKey);
  car.keyWrap = static_cast<std::uint32_t>(change->wrap);
  car.previousNode = static_cast<std::uint32_t>(previous);
  car.node = static_cast<std::uint32_t>(found);
  car.segmentChanged = found != previous ? 1u : 0u;
  return true;
}

}  // namespace kamata::sim
