#pragma once
// The words of a car that the contact of the cars touches (0x20D028 and 0x20CA88; sim/contact_stage.h, sim/car_contact.h), as a record of their own: the
// members have the names and types of `sim::Car`'s, so a stage written over the cars takes this view or a `Car` alike (the stage is a template over the
// car type), and its map sits inside the car's map (records_test checks it by name). The contact reads a whole ring of cars each call, and a whole car is
// 3.8 KB of about 600 fields: the view reads and stores only the 83 words it needs (simstate.md 7.3.4, 7.5; the debt register's row on the views of the cars).
#include <cstdint>

#include "car_view_offset.h"
#include "core/vec4.h"
#include "field_map.h"
#include "record_at.h"
#include "race_in_flight.h"

namespace kamata::v1 {

struct ContactCarView {
  core::Mat4 carMatrix;          // 0x3E0
  core::Mat4 frameRotation;      // 0x420
  core::Vec4 carPosition;        // 0x10
  core::Vec4 angles;             // 0x20
  core::Vec4 positionBefore;     // 0x30
  core::Vec4 anglesBefore;       // 0x40
  core::Vec4 velocity;           // 0xD0
  core::Vec4 lastLocalVelocity;  // 0x160
  core::Vec4 lastVelocity;       // 0x170
  float lateral;                 // 0x1CC
  std::uint32_t keyByRing;       // 0x1F0
  std::uint32_t contacts;        // 0xE08
  std::uint32_t restart;         // 0xE0C
  std::uint32_t apart;           // 0xE10
  std::int32_t impact;           // 0xE14
  std::uint16_t againstEdge;     // 0x1E6
};

inline constexpr std::uint32_t kContactCarViewBlockBytes = 0xE18;

inline constexpr auto kContactCarViewMap = std::to_array<FieldEntry>({
    KAMATA_CAR_VIEW_FIELD(ContactCarView, carMatrix, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, frameRotation, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, carPosition, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, angles, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, positionBefore, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, anglesBefore, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, velocity, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, lastLocalVelocity, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, lastVelocity, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, lateral, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, keyByRing, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, contacts, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, restart, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, apart, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, impact, State),
    KAMATA_CAR_VIEW_FIELD(ContactCarView, againstEdge, State),
});
static_assert(validMap<kContactCarViewBlockBytes>(kContactCarViewMap, sizeof(ContactCarView), alignof(ContactCarView)));

using ContactCarsInFlight = RaceCarsInFlight<ContactCarView, kContactCarViewMap>;
using ContactCarAt = RecordAt<ContactCarView, kContactCarViewMap>;

}  // namespace kamata::v1
