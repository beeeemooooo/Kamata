#pragma once
// The race's list of cars in guest memory: the count at 0x01DBFD14 and the car pointers from 0x01DBFD54, for the thunks that have not been converted to the
// race record yet (0x20D028 and the snapshot of the cars it makes). The functions over the list that have stages (0x20C840, 0x20C890, 0x215758, 0x2158D8, 0x215BD8) read it
// through `sim::Race` (race_in_flight.h).
#include <cstdint>

namespace kamata::v1 {

inline constexpr std::uint32_t kRaceListCount = 0x1DBFD14;  // the count of cars
inline constexpr std::uint32_t kRaceListCars = 0x1DBFD54;   // the car pointers

}  // namespace kamata::v1
