#pragma once
// Where a point is along and across a segment of the course (0x20BDC8 for a record, 0x20BFB0 for a car, which then keeps the position
// in a key and a lane): the point less the segment's start, turned about y by the segment's angle, its x brought into [0, length]
// (the length itself changes with the z: a taper), and from those a fraction along the segment, the distance along it counted from
// the far end when the course runs the other way, and the distance across it over the width of its side. Ported from the instruction
// order; the roles are assumed. Pure functions of values; where the values live is in src/sim/road_record.h and tests/v1/thunks/road_map.h, thunk_20bfb0.cpp
// and docs/behaviour/fields-car.md.
#include <cstdint>
#include <optional>

#include "core/convert.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/lane.h"

namespace kamata::sim {

struct SegmentRecord {
  float angle;
  float length, taper;
  float leftWidth, rightWidth;  // the width on the side of a negative or a positive z
  float leftRoom, rightRoom;
};

struct SegmentCoordinates {
  core::Vec4 difference;      // the point less the start
  core::Mat4 matrix;          // the turn
  core::Vec4 local;           // the difference turned, with its x clamped
  float length;               // the segment's length at this z
  float fraction;             // along / length, at most 1
  float alongFromStart;       // length times the fraction, or the length less that when the course runs the other way
  float width;                // of the side the z is on
  float acrossOverWidth;
  float room;                 // the segment's room on the side the z is on
  float acrossOverRoom;
  float roomLeft;             // the width less the distance across on that side (the width plus it for a negative z)
  float laneFraction;         // nodeFraction (lane.h) of the z in the room of each side
};

inline SegmentCoordinates segmentCoordinates(const core::Vec4& start, const core::Vec4& point, const SegmentRecord& segment, bool ascending) {
  SegmentCoordinates out{};
  out.difference = core::subtract(point, start);
  out.matrix = core::turnedAboutY(segment.angle);
  out.local = core::transform(out.matrix, out.difference);
  out.length = segment.length + segment.taper * out.local.z;
  if (out.local.x < 0.0f) out.local.x = 0.0f;
  if (out.length < out.local.x) out.local.x = out.length;
  const float ratio = out.local.x / out.length;
  out.fraction = 1.0f < ratio ? 1.0f : ratio;
  const float scaled = segment.length * out.fraction;
  out.alongFromStart = ascending ? scaled : segment.length - scaled;
  const bool right = 0.0f <= out.local.z;
  out.width = right ? segment.rightWidth : segment.leftWidth;
  out.acrossOverWidth = out.local.z / out.width;
  out.room = right ? segment.rightRoom : segment.leftRoom;
  out.acrossOverRoom = out.local.z / out.room;
  out.roomLeft = out.local.z < 0.0f ? out.width + out.local.z : out.width - out.local.z;
  out.laneFraction = nodeFraction(out.local.z, segment.leftRoom, segment.rightRoom);
  return out;
}

inline constexpr std::int32_t kKeysPerLapStep = 2000;  // per node of the ring, when the course wraps in either direction

// How a car's key was last brought back into its lap (the word the track key and the change of segment keep).
enum class KeyWrap : std::int32_t { None = 0, Forwards = 1, Backwards = 2 };

// The size of a lap in keys: a step of 2000 for each node of the ring the key laps in.
inline std::int32_t lapKeys(std::int32_t modulus) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(modulus) * static_cast<std::uint32_t>(kKeysPerLapStep));
}

struct TrackKeyInputs {
  std::int32_t base;          // the car's key at the start of the segment (an integer in a word the original loads as a float)
  float alongFromStart;       // from segmentCoordinates
  std::int32_t previous;      // the car's key last tick
  std::int32_t modulus;       // the word the key is reduced by (assumed the ring size); must be positive (the original traps on zero)
  KeyWrap wrapMode;           // how the key was last brought back into its lap
  float rateScale, timeStep;
};

struct TrackKey {
  std::int32_t key;
  std::int32_t wrapped;       // the key reduced by the ring
  float rate;                 // the key's change over the time step, scaled
};

// 0x20BFB0: the car's key is the segment's base plus a hundred times the distance along it; its change since last tick (a lap step
// of 2000 per node added when it wrapped one way or taken off when it wrapped the other) gives a rate.
inline TrackKey advanceTrackKey(const TrackKeyInputs& in) {
  TrackKey out{};
  out.key = core::softFloatToInt32(static_cast<float>(in.base) + in.alongFromStart * 100.0f);
  std::int32_t change = static_cast<std::int32_t>(static_cast<std::uint32_t>(out.key) - static_cast<std::uint32_t>(in.previous));
  out.wrapped = static_cast<std::int32_t>(static_cast<std::uint32_t>(out.key) + static_cast<std::uint32_t>(in.modulus)) % in.modulus;
  if (in.wrapMode == KeyWrap::Forwards) change = core::addWrapped(lapKeys(in.modulus), change);
  else if (in.wrapMode == KeyWrap::Backwards) change = core::subtractWrapped(change, lapKeys(in.modulus));
  out.rate = (static_cast<float>(change) * in.rateScale) / in.timeStep;
  return out;
}

// 0x20DFE8: where a place is along and across the segment that starts at a node, for the cinematic's cars (a record's `lengthWord` is the length in hundredths). The place less the start, turned about y by the
// segment's road angle; x over the length word times 0.01 is the fraction along (not held to [0, 1]: it differs from `segmentCoordinates`, which clamps) and z over the width of the side it is on is the distance
// across over the width. Empty for a length word or a width of 0 (the original divides by it).
struct PlaceOnSegment {
  float along, across;
};

inline std::optional<PlaceOnSegment> placeOnSegment(const core::Vec4& start, float roadAngle, std::int32_t lengthWord, float leftWidth, float rightWidth, const core::Vec4& point) {
  constexpr float kLengthScale = 0.01f;   // the word at 0x332B60
  if (lengthWord == 0 || leftWidth == 0.0f || rightWidth == 0.0f) return std::nullopt;
  const core::Vec4 local = core::transform(core::turnedAboutY(roadAngle), core::subtract(point, start));
  const float width = 0.0f <= local.z ? rightWidth : leftWidth;
  return PlaceOnSegment{local.x / (static_cast<float>(lengthWord) * kLengthScale), local.z / width};
}

}  // namespace kamata::sim
