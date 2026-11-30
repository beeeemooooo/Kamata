#pragma once
// The rival courses a Time Attack total record beats (rule of the results handler `0x26F6E0`, K8 U6): each of the four rivals has a course in each of the first two classes (`rival_course`, class + 2 * rival); a record on that course
// in that class marks the rival's course beaten (0xFF) and raises the rival's challenge state; a rival that reaches "available" opens a challenge, and the first one opens the mode list's second mode.
#include <cstddef>
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

inline constexpr std::size_t kRivalCount = 4;

// The rival's course of the class is `course`: it is marked beaten and the rival's state rises. False (nothing changed) when it is another course.
bool beatRivalCourse(Record& record, int time_attack_class, std::size_t rival, std::uint8_t course);

// When the rival's state is "available": the open count rises and the mode list's second mode is unlocked (the count of unlocked modes rises with it, once). False when it is not available.
bool openRivalChallenge(Record& record, std::size_t rival);

}  // namespace kamata::career
