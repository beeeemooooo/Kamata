#pragma once
// The course kind (D1949 8): the game numbers a course and its direction as one index, `course + 7 * direction` (a course group is 0 to 6; a reverse run follows the forward ones). The history entry's byte
// (`course_and_direction`), the Time Attack's tables (`lap_sectors`, the best laps and totals of a course kind) and the free run's award read it; one definition for all of them.
#include <cstdint>

namespace kamata::career {

inline constexpr std::uint32_t kCoursesPerDirection = 7;

constexpr std::uint32_t course_kind(std::uint32_t course, std::uint32_t direction) { return course + direction * kCoursesPerDirection; }

}  // namespace kamata::career
