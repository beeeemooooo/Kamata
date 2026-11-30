#pragma once
// The field map of a wheel record (docs/behaviour/fields-wheel.md, simstate.md 4 and 7): where each member of sim::Wheel sits in the game's wheel
// record, built on the offsets of wheel_fields.h. The four wheels of a car are at car + wheel::kFirstWheelInCar, every wheel::kWheelStride. The
// wheel's constants (its lift and the suspension's mount, travel, spring rate, dampers and lever ratio) are not here: they are `sim::WheelBody`'s, with a map of
// their own over the same record (wheel_body_map.h; simstate.md 7.14). The classes are the best known (assumed); the travel limit is state: the ground stage
// roughens it.
#include <array>

#include "field_map.h"
#include "record_io.h"
#include "sim/wheel_record.h"
#include "wheel_fields.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kSuspension = wheel::kSuspension;

inline constexpr auto kWheelMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::Wheel, rideValue, wheel::kRideValue, State),
    KAMATA_FIELD(sim::Wheel, anchor, wheel::kAnchor, State),
    KAMATA_FIELD(sim::Wheel, anchorWorld, wheel::kAnchorWorld, State),
    KAMATA_FIELD(sim::Wheel, spreadInput, wheel::kSpreadInput, State),
    KAMATA_FIELD(sim::Wheel, spreadTurned, wheel::kSpreadTurned, State),
    KAMATA_FIELD(sim::Wheel, spinAngle, wheel::kSpinAngle, State),
    KAMATA_FIELD(sim::Wheel, steeringAngleWrapped, wheel::kSteeringAngleWrapped, State),
    KAMATA_FIELD(sim::Wheel, spreadForce, wheel::kSpreadForce, State),
    KAMATA_FIELD(sim::Wheel, spreadSettled, wheel::kSpreadSettled, State),
    KAMATA_FIELD(sim::Wheel, spreadKept, wheel::kSpreadKept, State),
    KAMATA_FIELD(sim::Wheel, atLimit, wheel::kAtLimitFlag, State),
    KAMATA_FIELD(sim::Wheel, contact, wheel::kContact, State),
    KAMATA_FIELD(sim::Wheel, bearing, wheel::kBearing, State),
    KAMATA_FIELD(sim::Wheel, incline, wheel::kIncline, State),
    KAMATA_FIELD(sim::Wheel, point, wheel::kPoint, State),
    KAMATA_FIELD(sim::Wheel, frameFrom, wheel::kFrameFrom, State),
    KAMATA_FIELD(sim::Wheel, frameTo, wheel::kFrameTo, State),
    KAMATA_FIELD(sim::Wheel, mountWorld, wheel::kMountWorld, State),
    KAMATA_FIELD(sim::Wheel, suspension.travel, kSuspension + wheel::kTravel, State),
    KAMATA_FIELD(sim::Wheel, suspension.previousTravel, kSuspension + wheel::kPreviousTravel, State),
    KAMATA_FIELD(sim::Wheel, suspension.travelRateChange, kSuspension + wheel::kRateChange, State),
    KAMATA_FIELD(sim::Wheel, suspension.travelRate, kSuspension + wheel::kTravelRate, State),
    KAMATA_FIELD(sim::Wheel, suspension.damperForce, kSuspension + wheel::kDamperForce, State),
    KAMATA_FIELD(sim::Wheel, suspension.travelForce, kSuspension + wheel::kTravelForce, State),
    KAMATA_FIELD(sim::Wheel, suspension.velocity, kSuspension + wheel::kVelocity, State),
    KAMATA_FIELD(sim::Wheel, suspension.travelLimit, kSuspension + wheel::kTravelLimit, State),
    KAMATA_FIELD(sim::Wheel, suspension.lag, kSuspension + wheel::kLag, State),
    KAMATA_FIELD(sim::Wheel, suspension.raiseValue, kSuspension + wheel::kRaiseValue, State),
    KAMATA_FIELD(sim::Wheel, suspension.totalForce, kSuspension + wheel::kTotalForce, State),
    KAMATA_FIELD(sim::Wheel, suspension.springForce, kSuspension + wheel::kSpringForce, State),
});
static_assert(validMap<wheel::kWheelStride>(kWheelMap, sizeof(sim::Wheel)));

// The counts of the car that the travel step raises, in the car's block (a fragment of the car's map; the car record will hold it).
inline constexpr auto kCarWheelCountsMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::CarWheelCounts, floorHits, wheel::kCarFloorHits, State),
    KAMATA_FIELD(sim::CarWheelCounts, wheelsDown, wheel::kCarWheelsDown, State),
});
static_assert(validMap<wheel::kCarWheelsDown + 4>(kCarWheelCountsMap, sizeof(sim::CarWheelCounts)));

inline sim::Wheel readWheel(Call& call, std::uint32_t wheelRecord) { return readRecord<sim::Wheel>(call, wheelRecord, kWheelMap); }
inline sim::CarWheelCounts readCarWheelCounts(Call& call, std::uint32_t car) { return readRecord<sim::CarWheelCounts>(call, car, kCarWheelCountsMap); }

inline std::uint32_t wheelRecordOf(std::uint32_t car, int index) {
  return car + wheel::kFirstWheelInCar + static_cast<std::uint32_t>(index) * wheel::kWheelStride;
}

}  // namespace kamata::v1
