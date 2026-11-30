// The root's members and what the cars in turn call (docs/behaviour/simstate.md 8.5, 8.9).
#include <cstddef>
#include <optional>

#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/car_order_stage.h"
#include "sim/car_ring_stage.h"
#include "sim/car_update_stage.h"
#include "sim/contact_stage.h"
#include "sim/neighbours_stage.h"
#include "sim/player_snapshot_stage.h"
#include "sim/road_stage.h"
#include "sim/status_slot_stage.h"

namespace kamata::sim {

using bound::fail;

void BoundTree::neighboursOfAllCars() {
  requireCarsFit("neighboursOfAllCars");
  const std::int32_t modulus = course_.ring();
  if (!neighboursApply(state_.race, modulus)) fail("neighboursOfAllCars", "no neighbours without a positive ring or with a car in the list twice");
  stepAllNeighbours(state_.race, modulus, [this](std::uint32_t ref) { return carAt(ref).trackKey; }, cars());
}

void BoundTree::carUpdate(std::uint32_t car) { stepPlayerCarUpdate(car, *this); }

void BoundTree::computerCarUpdate(std::uint32_t car) { stepComputerCarUpdate(car, state_.race.gameMode, *this); }

void BoundTree::excursionMark(std::uint32_t index) {
  const std::optional<ExcursionRefs> refs = excursionRefs(state_.race, index);
  const std::size_t record = kFirstComputerRecord + index;
  if (!refs || record >= state_.playerSounds.size()) fail("excursionMark", "asks for a car beyond the race's lists");
  stepExcursionMark(carAt(refs->listed), carAt(refs->computer), state_.playerSounds[record], data_.constants.excursionMark);
}

void BoundTree::carsInTurn() {
  if (!stepCarsInTurn(state_.race, data_.constants.positionScale, cars(), *this)) fail("carsInTurn", "the ring of cars is entered at a cursor outside it");
}

void BoundTree::rankCars() {
  requireCarsFit("rankCars");
  stepRankCars(state_.race, cars());
}

void BoundTree::statusSlots() {
  stepStatusSlots(
      [this](std::uint32_t slot) -> PlayerStatus& {
        if (slot >= state_.status.size()) fail("statusSlots", "a slot outside the table");
        return state_.status[slot];
      },
      [this](std::int32_t index) {
        return bound::entry(data_.constants.statusCeilings, static_cast<std::size_t>(index), "statusSlots", "a ceiling outside the table");
      },
      [this] { fadeTrails(); });
}

void BoundTree::clearRestarts() {
  requireCarsFit("clearRestarts");
  stepClearRestarts(state_.race, cars());
}

void BoundTree::orderCars() {
  requireCarsFit("orderCars");
  stepOrderCars(state_.race, course_.ring(), cars());
}

void BoundTree::contacts(std::uint32_t car) {
  switch (stepCarContacts(car, state_.race, data_.constants.contact, course_.ring(), cars(), bodies())) {
    case ContactOutcome::Done: return;
    case ContactOutcome::CountOutsideRace: fail("contacts", "the race's count of cars is outside its arrays");
    case ContactOutcome::StartOutsideList: fail("contacts", "the starting place is not in the list");
    case ContactOutcome::CarListedTwice: fail("contacts", "a car is listed twice");
    case ContactOutcome::KeyRingIsZero: fail("contacts", "the keys are wrapped by zero");
    case ContactOutcome::KeyRingNegative: fail("contacts", "the ring of the keys is not positive");
  }
}

void BoundTree::roadAlignment(std::uint32_t car) {
  Car& c = carAt(car);
  stepRoadAlignment(
      c, data_.constants.roadAlignment, table(), [this](std::int32_t node) { return course_.roadAngle(node); },
      [this, &c] { return lookUpHeight(c.carPosition, static_cast<std::int32_t>(c.node)); });
}

}  // namespace kamata::sim
