#pragma once
// 0x20C358 (after the search of 0x20E8F0 has found the segment the car is in): when the car has moved to another segment, its key is
// moved by the lengths of the segments between the two, the short way round the ring, and then the key is judged against the last
// one: how far it moved, when that is a hundred or more, is added to a running total (kept at 2,000,000,000 at most) and the last key
// is replaced, and the key is brought back into its lap when it has left it. The original looks for the way round by trying one step
// more each time, and never ends when the found segment is not on the ring (outside 0 to ringSize - 1); ours: this port gives up after
// the ring and returns nothing. The roles are assumed. Pure functions of values; where the values live is in
// tests/v1/thunks/thunk_20c358.cpp and docs/behaviour/fields-car.md. `lengthOf` is the callable `std::int32_t(std::int32_t)` that reads
// the length of a segment.
#include <cstdint>
#include <optional>

#include "core/convert.h"
#include "sim/course.h"
#include "sim/segment.h"

namespace kamata::sim {

inline constexpr std::int32_t kMoveCountedFrom = 100;        // a move of less than this adds nothing to the total and keeps the last key
inline constexpr std::int32_t kTravelledLimit = 2000000000;  // the total stops here

// The key after the car has gone from segment `previous` to segment `found` (both in 0 to ringSize - 1; the ring size must be positive,
// the original traps on zero): it gains the lengths it passed when it went the way the course runs and loses them when it went the
// other way. Nothing when `found` is not on the ring.
template <class LengthOf>
std::optional<std::int32_t> keyAcrossSegments(std::int32_t previous, std::int32_t found, std::int32_t ringSize, bool ascending, std::int32_t key,
                                              LengthOf lengthOf) {
  if (found == previous) return key;
  for (std::int32_t steps = 1; steps <= ringSize; ++steps) {
    const bool wentAlong = found == ringOffset(previous, steps, ascending, ringSize);  // along the way the car drives (behind, when the move is the other way)
    const bool wentAgainst = found == ringOffset(previous, steps, !ascending, ringSize);
    if (!wentAlong && !wentAgainst) continue;
    // Going the way the course runs the car passes the segment it was in and the steps - 1 after it; going the other way, the steps before it.
    for (std::int32_t at = wentAlong ? 0 : 1; at < (wentAlong ? steps : steps + 1); ++at) {
      const std::int32_t segment = ringOffset(previous, at, ascending == wentAlong, ringSize);
      key = wentAlong ? core::addWrapped(key, lengthOf(segment)) : core::subtractWrapped(key, lengthOf(segment));
    }
    return key;
  }
  return std::nullopt;
}

struct MoveCount {
  std::int32_t travelled, lastKey;
};

// How far the key has moved since the last key, counted into the total when it is a hundred or more.
inline MoveCount countMove(std::int32_t key, std::int32_t lastKey, std::int32_t travelled) {
  const std::int32_t moved = core::subtractWrapped(key, lastKey);
  const std::int32_t size = moved < 0 ? core::subtractWrapped(0, moved) : moved;
  if (size / kMoveCountedFrom <= 0) return {travelled, lastKey};
  const std::int32_t total = core::addWrapped(travelled, size);
  return {kTravelledLimit - 1 < total ? kTravelledLimit : total, key};
}

struct LapWrap {
  std::int32_t key;
  KeyWrap wrap;
};

// The key brought back into its lap (lapKeys of the modulus) when it is over the lap or under minus the lap.
inline LapWrap wrapIntoLap(std::int32_t key, std::int32_t modulus) {
  const std::int32_t lap = lapKeys(modulus);
  if (lap < key) return {core::subtractWrapped(key, lap), KeyWrap::Forwards};
  if (key < core::subtractWrapped(0, lap)) return {core::addWrapped(key, lap), KeyWrap::Backwards};
  return {key, KeyWrap::None};
}

struct SegmentChangeInputs {
  std::int32_t previous, found;   // the car's segment and the one the search found
  std::int32_t ringSize;          // the number of segments
  bool ascending;                 // the car drives up the segment numbers (the reverse word is nonzero): the key grows with the segment number
  std::int32_t key;               // the car's key
  std::int32_t lastKey;
  std::int32_t travelled;         // the running total
  std::int32_t modulus;           // the ring the key laps in, in nodes
};

struct SegmentChange {
  std::int32_t key, lastKey, travelled;
  KeyWrap wrap;
};

template <class LengthOf>
std::optional<SegmentChange> changeSegment(const SegmentChangeInputs& in, LengthOf lengthOf) {
  const std::optional<std::int32_t> moved = keyAcrossSegments(in.previous, in.found, in.ringSize, in.ascending, in.key, lengthOf);
  if (!moved) return std::nullopt;
  const MoveCount count = countMove(*moved, in.lastKey, in.travelled);
  const LapWrap lap = wrapIntoLap(*moved, in.modulus);
  return SegmentChange{lap.key, count.lastKey, count.travelled, lap.wrap};
}

}  // namespace kamata::sim
