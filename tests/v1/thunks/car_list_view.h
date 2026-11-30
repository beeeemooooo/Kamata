#pragma once
// The few words of a car that the functions over the race's list of cars touch (0x20C840, 0x20C890, 0x215758; sim/car_order_stage.h), as a record of
// their own: the members have the names and types of `sim::Car`'s, so a stage written over `carAt(ref)` takes this view or a `Car` alike. Its map sits
// inside the car's map (records_test checks it by name). The V0 harness lays the cars of these functions 0x20 bytes apart, so a whole car per list
// entry would overlap its neighbours; the view reads and stores only these words (simstate.md 7.3.2, 7.5).
#include <array>
#include <cstdint>

#include "car_view_offset.h"
#include "field_map.h"
#include "race_in_flight.h"

namespace kamata::v1 {

struct CarListView {
  std::uint32_t keyByRing;     // 0x1F0
  std::uint32_t trackKey;      // 0x1F4
  std::uint32_t rank;          // 0xC64
  std::uint32_t previousRank;  // 0xC68
  std::uint32_t contacts;      // 0xE08
  std::uint32_t restart;       // 0xE0C
  std::int32_t impact;         // 0xE14
};

inline constexpr std::uint32_t kCarListViewBlockBytes = 0xE18;

inline constexpr auto kCarListViewMap = std::to_array<FieldEntry>({
    KAMATA_CAR_VIEW_FIELD(CarListView, keyByRing, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, trackKey, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, rank, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, previousRank, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, contacts, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, restart, State),
    KAMATA_CAR_VIEW_FIELD(CarListView, impact, State),
});
static_assert(validMap<kCarListViewBlockBytes>(kCarListViewMap, sizeof(CarListView), alignof(CarListView)));

using RaceListCars = RaceCarsInFlight<CarListView, kCarListViewMap>;

}  // namespace kamata::v1
