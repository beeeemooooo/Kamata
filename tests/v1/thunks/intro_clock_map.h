#pragma once
// The flyover's clock (sim/intro_clock.h) in the original's memory: the two words the camera function 0x241158 keeps at 0x1D691B0 (its state record is at 0x1D69160: the camera path section
// it plays at +0, the section's records at +0x10, the counter at +0x50, the skip at +0x54). Hand-written; the clock is the only member of the aggregate that lives there.
#include <array>

#include "field_map.h"
#include "sim/intro_clock.h"

namespace kamata::v1 {

namespace intro {
inline constexpr std::uint32_t kStateRecord = 0x1D69160;                       // the camera function's own record
inline constexpr std::uint32_t kSection = kStateRecord, kRecords = kStateRecord + 0x10;   // the section of the camera path the flyover plays, and where its records are
inline constexpr std::uint32_t kClock = kStateRecord + 0x50, kClockBytes = 8;   // counter, skip
inline constexpr std::uint32_t kRecordBytes = 16, kEndFrameInRecord = 2;   // the end frame is the halfword at +2 of a record (CAMERA_PATH.md 2)
inline constexpr std::uint32_t kSectionCountOffset = 8, kLargestSectionCount = 64;   // the record count is at +8 of the section; a count above the disc's largest (5 shots) is a pointer that is not one
}  // namespace intro

inline constexpr auto kIntroClockMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::IntroClock, counter, 0x0, State),
    KAMATA_FIELD(sim::IntroClock, skip, 0x4, State),
});
static_assert(validMap<intro::kClockBytes>(kIntroClockMap, sizeof(sim::IntroClock), alignof(sim::IntroClock)));

}  // namespace kamata::v1
