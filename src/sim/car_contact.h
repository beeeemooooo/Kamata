#pragma once
// 0x20D028: the contact of one car with the other cars of the race (assumed from the arithmetic: cars that touch push each other apart and
// swap some of their speed). The other cars are taken from the race's list sorted by place, starting from a stored place and going back
// round it. A pair is dropped at once when the cars are too far apart along the course (a folded gap of over 800), their values at +0x1CC
// differ by over 6 (assumed: lateral places), or they are over 6 apart on the ground; the footprint test of 0x20CA88 is then asked (its
// answer only decides whether the pair's flag bits are cleared). A pair whose heights differ by 2 or more is kept apart by a flag and
// only has its lower car lowered, until the heights differ by 2; the others go through two passes (the first car against the second's
// footprint, then the second against the first's): each corner of the car, moved by the other car's frame and by the relative velocity,
// is tested against two edges of the other's footprint (picked by which quarter the corner's displacement points to); a corner whose path
// crosses an edge pushes the cars apart along the other car's axes and changes their velocities. A function of the car records it is given
// (`ContactParty`: a car, or a narrower view of one with the members used here, and its body), which it changes in place: the car's position,
// its velocity and its contact words. The original's work record (the offsets, frames, corners and cross products of the passes, which it
// keeps in the scratchpad) is not kept: nothing reads a word of it across a call (behaviour/scratch-census.md), and what one step of a pass
// hands to the next is passed as values. The stage that reaches the cars is stepCarContacts (contact_stage.h). The roles are assumed.
//
// Preconditions (the stage reports them and stores nothing, contact_stage.h): at most `kMaxRaceCars` listed cars, `start` from 0 to the count, and a
// positive ring `modulus` when a car other than the first is listed.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "core/convert.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/car_body_record.h"
#include "sim/course.h"
#include "sim/quad_overlap.h"
#include "sim/race.h"

namespace kamata::sim {

inline constexpr std::int32_t kContactGapLimit = 800;   // the most a folded gap along the course may be (0x320 either way)
inline constexpr float kValueLimit = 6.0f;              // the most the two cars' values at +0x1CC may differ by (an immediate)
inline constexpr float kDistanceLimit = 6.0f;           // and the most they may be apart on the ground (an immediate)
inline constexpr float kHeightApart = 2.0f;             // an immediate
inline constexpr float kRelativeSlack = 5.0f;           // added to the relative speed across the other car's axis when its edge is even
inline constexpr float kRelativeSlackOdd = 8.0f;        // and when it is odd
inline constexpr float kImpactCeiling = 20.0f;
inline constexpr float kImpactScale = 255.0f;

// A car of the contact: its record (`Car`, or a view of it with the members the contact uses: carPosition, velocity, positionBefore, lastLocalVelocity,
// lastVelocity, carMatrix, frameRotation, lateral, angles, anglesBefore, keyByRing, againstEdge, contacts, restart, apart and impact) and its body (its
// footprint and its number).
template <class CarT>
struct ContactParty {
  CarT* car = nullptr;
  const CarBody* body = nullptr;
};

struct ContactConstants {
  float cornerMargin;            // gp - 0x7B1C: the first car's corners are moved this far towards zero in x
  float edgeMargin;              // gp - 0x7B18: and the other car's footprint points
  float pushSlack;               // gp - 0x7B14
  float edgeSide;                // the word at 0x333B1C (-0.0): the least second cross product that counts as the same side
  OverlapThresholds overlap;
};

// The four points of a car's footprint, from its body.
inline Footprint footprintOf(const CarBody& body) {
  Footprint points{};
  for (std::size_t i = 0; i < kFootprintPoints; ++i) points[i] = body.footprint[i];
  return points;
}

namespace car_contact_detail {

template <class CarT>
using Side = ContactParty<CarT>;

inline std::uint32_t bitOf(std::int32_t id) { return 1u << (static_cast<std::uint32_t>(id) & 31u); }
template <class CarT>
inline std::int32_t idOf(const Side<CarT>& side) { return static_cast<std::int32_t>(side.body->carNumber); }
template <class CarT>
inline bool flagged(const Side<CarT>& side, const Side<CarT>& other) { return ((side.car->apart >> (static_cast<std::uint32_t>(idOf(other)) & 31u)) & 1u) != 0; }

template <class CarT>
inline void clearFlags(Side<CarT>& first, Side<CarT>& second) {
  first.car->apart &= ~bitOf(idOf(second));
  second.car->apart &= ~bitOf(idOf(first));
}

// The gap of the keys on a ring of `modulus`, folded into the short way round (a gap of exactly half the ring stays).
inline std::int32_t foldedGap(std::int32_t keyDifference, std::int32_t modulus) { return ringDifference(keyDifference % modulus, 0, modulus); }

// Moves a coordinate towards zero by `margin` (past it, for a value nearer than that).
inline float movedIn(float value, float margin) { return 0.0f <= value ? value - margin : value + margin; }

// A pair at different heights (`dy`, the first car's less the second's, under 2 either way): the lower car is moved further down, until
// the heights differ by 2, and loses its vertical speed.
template <class CarT>
inline void settleHeights(Side<CarT>& first, Side<CarT>& second, float dy) {
  if (dy < 0.0f) {
    if (-kHeightApart < dy) {
      first.car->carPosition.y = first.car->carPosition.y - (dy + kHeightApart);
      first.car->velocity.y = 0.0f;
    }
  } else if (dy < kHeightApart) {
    second.car->carPosition.y = second.car->carPosition.y - (kHeightApart - dy);
    second.car->velocity.y = 0.0f;
  }
}

// The cars of a pass: in the first pass the first car is the one whose corners are tested (`x`) against the second's footprint (`y`), in
// the second pass the roles are swapped.
template <class CarT>
struct Pair {
  Side<CarT>& first;
  Side<CarT>& second;
  bool firstPass;
  Side<CarT>& x() const { return firstPass ? first : second; }
  Side<CarT>& y() const { return firstPass ? second : first; }
};

// The identity turned about y by minus `fromHeading`, moved by `offset`, and turned about y by `toHeading`.
inline core::Mat4 frameBetween(float fromHeading, const core::Vec4& offset, float toHeading) {
  core::Mat4 frame = core::rotateRows(core::rotationY(-fromHeading), core::identity());
  frame = core::translated(frame, offset);
  return core::rotateRows(core::rotationY(toHeading), frame);
}

// What a pass tests: x's corners in the velocity frame, the same in the other car's frame, and y's footprint points moved in.
struct PassPoints {
  std::array<core::Vec4, 4> corners, cornersInOther, otherPoints;
};

// What the contact bits of a pair's passes add up to (they are cleared once for the whole call, as the original does: the bits of earlier pairs stay in them).
struct ContactBits {
  std::uint32_t first = 0, second = 0;
};

// The push vector of the last crossing. Its w lane is the one the next pass's frame takes as its offset's w (the original keeps the vector in its work record
// and sets only x, y and z of it when it makes a frame): the lane reaches no x, y or z lane of what the passes store, and is carried as the original does.
struct PushCarry {
  core::Vec4 flat{};
};

// The frames from `x` to `y` (by position and by velocity), x's corners in them and y's footprint points moved in.
template <class CarT>
inline PassPoints preparePass(const Side<CarT>& x, const Side<CarT>& y, const ContactConstants& k, PushCarry& carry) {
  const core::Vec4 difference = core::subtract(x.car->carPosition, y.car->carPosition);
  carry.flat.x = difference.x;
  carry.flat.z = difference.z;
  carry.flat.y = 1.0f;
  const core::Mat4 toOther = frameBetween(x.car->angles.y, carry.flat, y.car->angles.y);
  core::Vec4 velocityOffset = core::subtract(x.car->positionBefore, y.car->positionBefore);
  velocityOffset.y = 0.0f;
  velocityOffset.w = 1.0f;
  const core::Mat4 velocityFrame = frameBetween(x.car->anglesBefore.y, velocityOffset, y.car->anglesBefore.y);
  PassPoints out{};
  for (std::size_t i = 0; i < 4; ++i) {
    core::Vec4 corner = x.body->footprint[i];
    corner.x = movedIn(corner.x, k.cornerMargin);
    out.cornersInOther[i] = core::transform(toOther, corner);
    out.corners[i] = core::transform(velocityFrame, corner);
  }
  out.otherPoints = {y.body->footprint[3], y.body->footprint[2], y.body->footprint[0], y.body->footprint[1]};
  for (core::Vec4& point : out.otherPoints) point.x = movedIn(point.x, k.edgeMargin);
  return out;
}

// The quarter of the corner's displacement: 0 when it points to the positive x and z, 1 positive x and negative z, 2 both negative, 3
// negative x and positive z.
inline std::int32_t quarterOf(const core::Vec4& displacement) {
  if (0.0f <= displacement.x) return 0.0f <= displacement.z ? 0 : 1;
  return 0.0f <= displacement.z ? 3 : 2;
}

// A crossing: the first point of the edge that was crossed (its index), the corner's displacement and the cross products that put the corner across it.
struct Crossing {
  std::int32_t edge;
  core::Vec4 displacement;
  float crossAlong, crossAcross;
};

// Whether the path of corner `corner` (from its place in the velocity frame to its place in the other car's) crosses edge `edge` of the
// two the quarter picks: the end points of the edge on both sides of the path, and the corner's two places on both sides of the edge.
inline std::optional<Crossing> cornerCrossesEdge(std::size_t corner, std::int32_t quadrant, std::int32_t edge, const PassPoints& points, const ContactConstants& k) {
  const std::int32_t edgeFirst = (quadrant + edge) % 4;
  const std::int32_t edgeSecond = (quadrant + edge + 1) % 4;
  const std::size_t e0 = static_cast<std::size_t>(edgeFirst), e1 = static_cast<std::size_t>(edgeSecond);
  const core::Vec4 displacementAgain = core::subtract(points.cornersInOther[corner], points.corners[corner]);
  core::Vec4 crossFirst = core::crossProduct(displacementAgain, core::subtract(points.otherPoints[e0], points.cornersInOther[corner]));
  core::Vec4 crossSecond = core::crossProduct(displacementAgain, core::subtract(points.otherPoints[e1], points.cornersInOther[corner]));
  if (endpointsOnOneSide(crossFirst.y, crossSecond.y, k.edgeSide)) return std::nullopt;
  const core::Vec4 along = core::subtract(points.otherPoints[e1], points.otherPoints[e0]);
  crossFirst = core::crossProduct(along, core::subtract(points.corners[corner], points.otherPoints[e1]));
  crossSecond = core::crossProduct(along, core::subtract(points.cornersInOther[corner], points.otherPoints[e1]));
  if (endpointsOnOneSide(crossFirst.y, crossSecond.y, k.edgeSide)) return std::nullopt;
  return Crossing{edgeFirst, displacementAgain, crossFirst.y, crossSecond.y};
}

// What a crossing does: the contact bits, the push (a share of the displacement that depends on how far the corner is across the edge,
// along the other car's axis the edge is not on), the relative velocity widened by a slack, the last-touched words, the impact level, and
// the velocities.
template <class CarT>
inline void respond(const Pair<CarT>& p, std::uint32_t cornerBit, const Crossing& crossing, const ContactConstants& k, ContactBits& bits, PushCarry& carry) {
  CarT& x = *p.x().car;
  CarT& y = *p.y().car;
  const std::uint32_t edgeBit = 1u << (crossing.edge + 4);
  if (p.firstPass) {
    bits.first |= cornerBit;
    bits.second |= edgeBit;
  } else {
    bits.second |= cornerBit;
    bits.first |= edgeBit;
  }
  float sum = crossing.crossAlong < 0.0f ? -crossing.crossAlong : crossing.crossAlong;
  sum = crossing.crossAcross < 0.0f ? sum - crossing.crossAcross : sum + crossing.crossAcross;
  const float magnitude = crossing.crossAcross < 0.0f ? -crossing.crossAcross : crossing.crossAcross;
  core::Vec4& flat = carry.flat;
  flat = core::scale(crossing.displacement, (magnitude + k.pushSlack) / sum);
  const core::Mat4 pushFrame = core::rotateRows(core::rotationY(-y.angles.y), core::identity());
  const bool oddEdge = (crossing.edge & 1) != 0;
  if (oddEdge) flat.z = 0.0f;
  else flat.x = 0.0f;
  flat = core::transform(pushFrame, flat);
  const core::Vec4 turnedVelocity = core::transform(y.frameRotation, x.lastVelocity);
  core::Vec4 relative = core::subtract(turnedVelocity, y.lastLocalVelocity);
  if (!oddEdge) {
    relative.x = 0.0f;
    relative.z = 0.0f < relative.z ? relative.z + kRelativeSlack : relative.z - kRelativeSlack;
  } else {
    relative.z = 0.0f;
    relative.x = 0.0f < relative.x ? relative.x + kRelativeSlackOdd : relative.x - kRelativeSlackOdd;
  }
  const core::Vec4 halfBack = core::transform(y.carMatrix, core::scale(relative, -0.5f));
  const core::Vec4 halfFront = core::transform(y.carMatrix, core::scale(relative, 0.5f));
  p.first.car->restart = bitOf(idOf(p.second));
  p.second.car->restart = bitOf(idOf(p.first));
  float impact = core::horizontalLength(relative.x, relative.z);
  if (kImpactCeiling < impact) impact = kImpactCeiling;
  impact = impact * kImpactScale / kImpactCeiling;
  const std::int32_t level = core::softFloatToInt32(impact);
  if (p.first.car->impact < level) p.first.car->impact = level;
  // The push goes to the first car when the second is against the course edge, else to the second: in the first pass the first car is
  // moved back by it and the second forward, in the second pass the other way round.
  const bool toFirst = static_cast<std::int16_t>(p.second.car->againstEdge) == 1;
  CarT& pushed = toFirst ? *p.first.car : *p.second.car;
  const bool forward = p.firstPass ? !toFirst : toFirst;
  if (forward) {
    pushed.carPosition.x = pushed.carPosition.x + flat.x;
    pushed.carPosition.z = pushed.carPosition.z + flat.z;
  } else {
    pushed.carPosition.x = pushed.carPosition.x - flat.x;
    pushed.carPosition.z = pushed.carPosition.z - flat.z;
  }
  if (x.contacts == 0) x.velocity = core::add(x.velocity, halfBack);
  if (y.contacts == 0) y.velocity = core::add(y.velocity, halfFront);
}

// One pass: every corner of the car `p.x()` against the footprint of `p.y()`.
template <class CarT>
inline void pass(const Pair<CarT>& p, const ContactConstants& k, ContactBits& bits, PushCarry& carry) {
  const PassPoints points = preparePass(p.x(), p.y(), k, carry);
  for (std::int32_t corner = 0; corner < 4; ++corner) {
    const std::size_t c = static_cast<std::size_t>(corner);
    const std::int32_t quadrant = quarterOf(core::subtract(points.cornersInOther[c], points.corners[c]));
    for (std::int32_t edge = 0; edge < 2; ++edge)
      if (const std::optional<Crossing> crossing = cornerCrossesEdge(c, quadrant, edge, points, k)) respond(p, 1u << corner, *crossing, k, bits, carry);
  }
}

}  // namespace car_contact_detail

// The whole of 0x20D028 for `first` against the cars `listed` (the race's list sorted by place; the entry of the first car itself is
// null), walking back round the list from the place `start`. The cars are changed in place and are different records (the stage refuses a list that names one
// twice); only the first car's entry of `listed` may be null.
template <class CarT>
inline void resolveCarContacts(ContactParty<CarT> first, std::span<ContactParty<CarT>* const> listed, std::int32_t start, const ContactConstants& k, std::int32_t modulus) {
  using namespace car_contact_detail;
  ContactBits bits;
  PushCarry carry;
  std::int32_t cursor = start;
  const std::int32_t count = static_cast<std::int32_t>(listed.size());
  for (std::int32_t seen = 0; seen < count; ++seen) {
    cursor = core::subtractWrapped(cursor, 1);
    if (cursor < 0) cursor = count - 1;
    if (listed[static_cast<std::size_t>(cursor)] == nullptr) continue;
    ContactParty<CarT>& second = *listed[static_cast<std::size_t>(cursor)];
    const std::int32_t gap = foldedGap(core::subtractWrapped(static_cast<std::int32_t>(second.car->keyByRing), static_cast<std::int32_t>(first.car->keyByRing)), modulus);
    if (!(static_cast<std::uint32_t>(core::addWrapped(gap, kContactGapLimit)) < 2u * kContactGapLimit + 1u)) {
      clearFlags(first, second);
      continue;
    }
    const float valueGap = second.car->lateral - first.car->lateral;
    if (kValueLimit < (valueGap < 0.0f ? -valueGap : valueGap)) {
      clearFlags(first, second);
      continue;
    }
    const core::Vec4 offset = core::subtract(first.car->carPosition, second.car->carPosition);
    if (kDistanceLimit < core::horizontalLength(offset.x, offset.z)) {
      clearFlags(first, second);
      continue;
    }
    if (quadOverlap(first.car->carMatrix, footprintOf(*first.body), second.car->carMatrix, footprintOf(*second.body), k.overlap) == Overlap::None) clearFlags(first, second);
    const float heightGap = offset.y;
    if (!flagged(first, second) && (kHeightApart <= heightGap || heightGap <= -kHeightApart)) {
      first.car->apart |= bitOf(idOf(second));
      second.car->apart |= bitOf(idOf(first));
    }
    if (flagged(first, second)) {
      settleHeights(first, second, heightGap);
      continue;
    }
    pass(Pair<CarT>{first, second, true}, k, bits, carry);
    pass(Pair<CarT>{first, second, false}, k, bits, carry);
    clearFlags(first, second);
    first.car->contacts |= bits.first;
    second.car->contacts |= bits.second;
  }
}

}  // namespace kamata::sim
