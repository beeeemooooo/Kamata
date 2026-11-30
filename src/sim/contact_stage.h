#pragma once
// The contact of the cars: 0x20D028, a car against the other cars of the race (car_contact.h has the arithmetic and the roles), and 0x20CA88, whether
// two cars' footprints overlap (quad_overlap.h), over the car records and the race record. The other cars are the ones the race's ring
// names, sorted by place, walked back round from the ring's cursor; a stage reaches a car through `carAt(ref)` (cars_by_ref.h), which gives the car a ref
// names: a `Car`, or a narrower view of one with the members the contact uses (simstate.md 7.3.4); the stages are templates over that type. Refs are
// passed on unresolved (a guest address in V1, an index plus one in `sim::step`; simstate.md 3.4). The kernel changes the cars in place: no copy of a car or
// of the original's work record is made (the original keeps that record in the scratchpad, where nothing reads it from one call to the next:
// behaviour/scratch-census.md).
//
// Preconditions the stage checks and reports before it stores anything (`ContactOutcome`). Ours, not the original's: a race of more cars than its arrays
// hold, a starting place outside the list, a car named twice in the ring (not a case the original was written for),
// and a ring of keys that is not positive when a car other than the first is listed. The original takes the last as its `break 7` when the ring is zero,
// after it has stored the cursor and the first pair's words of the work record; the stage stores nothing on it (simstate.md 7.4: ours).
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "sim/car_body_record.h"
#include "sim/car_contact.h"
#include "sim/cars_by_ref.h"
#include "sim/quad_overlap.h"
#include "sim/race.h"
#include "sim/race_record.h"

namespace kamata::sim {

enum class ContactOutcome { Done, CountOutsideRace, StartOutsideList, CarListedTwice, KeyRingIsZero, KeyRingNegative };

static_assert(std::size(Race{}.ringCars) == static_cast<std::size_t>(kMaxRaceCars), "the race's ring holds the most cars a race has");

namespace contact_detail {

// The preconditions of the ring: how many cars, where to start, no car twice, and a ring of keys that works when a car other than `firstRef` is listed.
inline ContactOutcome preconditions(const Race& race, std::uint32_t firstRef, std::int32_t modulus) {
  const std::int32_t count = race.carCount;
  if (count < 0 || count > kMaxRaceCars) return ContactOutcome::CountOutsideRace;
  if (count > 0 && (race.ringCursor < 0 || race.ringCursor > count)) return ContactOutcome::StartOutsideList;
  if (!refsDistinct(race.ringCars, count)) return ContactOutcome::CarListedTwice;
  bool others = false;
  for (std::size_t at = 0; at < static_cast<std::size_t>(count); ++at) others = others || race.ringCars[at] != firstRef;
  if (others && modulus <= 0) return modulus == 0 ? ContactOutcome::KeyRingIsZero : ContactOutcome::KeyRingNegative;
  return ContactOutcome::Done;
}

}  // namespace contact_detail

// 0x20D028: the car `firstRef` names against the others of the ring. `modulus` is the ring the keys are on (the course's).
// `bodyAt(ref)` is the body of the car a ref names (SimData in `Sim::step`, 7.14), read-only.
template <CarsByRef CarAt, class BodyAt>
[[nodiscard]] ContactOutcome stepCarContacts(std::uint32_t firstRef, const Race& race, const ContactConstants& constants, std::int32_t modulus,
                                              CarAt&& carAt, BodyAt&& bodyAt) {
  using CarT = std::remove_reference_t<std::invoke_result_t<CarAt&, std::uint32_t>>;
  if (const ContactOutcome outcome = contact_detail::preconditions(race, firstRef, modulus); outcome != ContactOutcome::Done) return outcome;
  const std::size_t count = static_cast<std::size_t>(race.carCount);
  const ContactParty<CarT> first{&carAt(firstRef), &bodyAt(firstRef)};
  std::array<ContactParty<CarT>, kMaxRaceCars> sides{};
  std::array<ContactParty<CarT>*, kMaxRaceCars> listed{};
  for (std::size_t at = 0; at < count; ++at) {
    if (race.ringCars[at] == firstRef) continue;
    sides[at] = {&carAt(race.ringCars[at]), &bodyAt(race.ringCars[at])};
    listed[at] = &sides[at];
  }
  resolveCarContacts(first, std::span<ContactParty<CarT>* const>(listed.data(), count), race.ringCursor, constants, modulus);
  return ContactOutcome::Done;
}

// 0x20CA88: whether the footprints of two cars overlap. The kind is what the original returns; the words it leaves in the work record are read by nothing
// and are not kept.
template <class CarT>
[[nodiscard]] Overlap stepQuadOverlap(const CarT& first, const CarBody& firstBody, const CarT& second, const CarBody& secondBody, const OverlapThresholds& thresholds) {
  return quadOverlap(first.carMatrix, footprintOf(firstBody), second.carMatrix, footprintOf(secondBody), thresholds);
}

}  // namespace kamata::sim
