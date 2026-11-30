#pragma once
// The wheel record of a car in guest memory, in one place (docs/behaviour/fields-wheel.md). Offsets are in bytes. A car holds
// four wheel records, the first at car + 0x4C0, every 0x1E0 bytes; the fields the wheel code touches sit 0x160 into a wheel
// record (`kFields`), the rest are in the record itself.
#include <cstdint>

namespace kamata::v1::wheel {

inline constexpr std::uint32_t kFirstWheelInCar = 0x4C0;
inline constexpr std::uint32_t kWheelStride = 0x1E0;

// In the wheel record.
inline constexpr std::uint32_t kRideValue = 0x04;        // the wheel's ride value, written after the spring code (0x2086A0)
inline constexpr std::uint32_t kAnchor = 0x10;           // vec4: the mount with the travel added
inline constexpr std::uint32_t kAnchorWorld = 0x20;      // vec4
inline constexpr std::uint32_t kSpreadInput = 0x30;      // vec4: turned by the spread frame into +0x40 (0x207F38)
inline constexpr std::uint32_t kSpreadTurned = 0x40;     // vec4
inline constexpr std::uint32_t kSpinAngle = 0x50;         // the wheel's angle, wrapped once each tick (0x2078C8)
inline constexpr std::uint32_t kSteeringAngleWrapped = 0x54;  // the car's steering angle wrapped once; wheels 0 and 1 only (for 2 and 3 the bytes are not known to be free)
inline constexpr std::uint32_t kSpreadForce = 0x80;      // vec4: the car's direction times this wheel's share
inline constexpr std::uint32_t kSpreadSettled = 0x90;    // vec4
inline constexpr std::uint32_t kSpreadKept = 0xA0;       // vec4: the settled force, zero when the wheel is not in contact
inline constexpr std::uint32_t kPublishedTotal = 0xA4;   // the spring and damper total, while the wheel is at its limit
inline constexpr std::uint32_t kAtLimitFlag = 0xB0;      // 1 or 0; 0x2086A0 and 0x207F38 read it as "in contact" (assumed role)
inline constexpr std::uint32_t kContact = 0xB4;          // nonzero: the wheel touches (a wheel particle is kind 1)
inline constexpr std::uint32_t kLift = 0xB8;             // added to the anchor's y for a wheel particle
inline constexpr std::uint32_t kBearing = 0xD0;          // the bearing and incline of the slope under the wheel (0x208308)
inline constexpr std::uint32_t kIncline = 0xD8;
inline constexpr std::uint32_t kPoint = 0xC0;            // vec4: a point the car attitude sums over the four wheels
inline constexpr std::uint32_t kFrameFrom = 0xE0;        // mat4: the slope frame back (placed by 0x208308)
inline constexpr std::uint32_t kFrameTo = 0x120;         // mat4: the slope frame (placed by 0x208308)
inline constexpr std::uint32_t kFields = 0x160;
inline constexpr std::uint32_t kSuspension = kFields;     // the members of sim::WheelSuspension, and the suspension's constants of sim::WheelBody, sit this far into the record
inline constexpr std::uint32_t kMountWorld = 0x170;      // vec4

// From `kFields`.
inline constexpr std::uint32_t kMount = 0x00;            // vec4
inline constexpr std::uint32_t kTravelMax = 0x30;
inline constexpr std::uint32_t kSpringRate = 0x34;
inline constexpr std::uint32_t kDamperRising = 0x38;
inline constexpr std::uint32_t kDamperFalling = 0x3C;
inline constexpr std::uint32_t kLeverRatio = 0x40;
inline constexpr std::uint32_t kTravel = 0x44;
inline constexpr std::uint32_t kPreviousTravel = 0x48;
inline constexpr std::uint32_t kRateChange = 0x4C;
inline constexpr std::uint32_t kTravelRate = 0x50;
inline constexpr std::uint32_t kDamperForce = 0x54;
inline constexpr std::uint32_t kTravelForce = 0x58;
inline constexpr std::uint32_t kVelocity = 0x5C;
inline constexpr std::uint32_t kTravelLimit = 0x60;
inline constexpr std::uint32_t kLag = 0x64;
inline constexpr std::uint32_t kRaiseValue = 0x68;
inline constexpr std::uint32_t kTotalForce = 0x6C;
inline constexpr std::uint32_t kSpringForce = 0x70;

// In the car.
inline constexpr std::uint32_t kCarMatrix = 0x3E0;
inline constexpr std::uint32_t kCarFloorHits = 0xC40;
inline constexpr std::uint32_t kCarWheelsDown = 0xC44;

}  // namespace kamata::v1::wheel
