#pragma once
// The few words of a car that the neighbour functions write (0x2158D8, 0x215BD8; sim/neighbours_stage.h): its two lists of seven cars with their gaps. The
// key along the course that the functions read of every car of the race is a lookup (`carKey`), not part of the view. The members have the names and types of `sim::Car`'s and the map
// takes its offsets from the car's map (car_view_offset.h), so a stage written over `carAt(ref)` takes this view or a `Car` alike. The V0 harness lays the
// cars of these functions 0x20 bytes apart; the view reads and stores only these words (simstate.md 7.3.4).
#include <array>
#include <cstdint>

#include "car_view_offset.h"
#include "field_map.h"
#include "race_in_flight.h"

namespace kamata::v1 {

struct CarNeighbourView {
  std::uint32_t carsAhead[7];
  std::int32_t aheadGaps[7];
  std::uint32_t carsBehind[7];
  std::int32_t behindGaps[7];
};

inline constexpr std::uint32_t kCarNeighbourViewBlockBytes = 0xE08;

inline constexpr auto kCarNeighbourViewMap = std::to_array<FieldEntry>({
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[0], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[1], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[2], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[3], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[4], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[5], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsAhead[6], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[0], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[1], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[2], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[3], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[4], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[5], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, aheadGaps[6], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[0], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[1], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[2], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[3], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[4], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[5], State),
    KAMATA_CAR_VIEW_REF(CarNeighbourView, carsBehind[6], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[0], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[1], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[2], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[3], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[4], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[5], State),
    KAMATA_CAR_VIEW_FIELD(CarNeighbourView, behindGaps[6], State),
});
static_assert(validMap<kCarNeighbourViewBlockBytes>(kCarNeighbourViewMap, sizeof(CarNeighbourView), alignof(CarNeighbourView)));

// The key of a car along the course (+0x1F4), read from guest memory: a lookup, nothing is stored through it.
inline std::int32_t carKey(Call& call, std::uint32_t car) { return call.readS32(car + carOffset("trackKey")); }

using RaceNeighbourCars = RaceCarsInFlight<CarNeighbourView, kCarNeighbourViewMap>;

}  // namespace kamata::v1
