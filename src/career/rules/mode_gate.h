#pragma once
// The race mode list's gate (rule RL08's pure part; inside the game's `0x275678`, the screen function of screen 0x1A): which rows of the list the player
// sees, and which items the record's car and unlock state keep shut. Lifted out of a screen function that also steps the screen and calls eight other
// functions: a V0 case would need all eight stubbed and the screen's state words set, and was not written in C2 (it is feasible: `v0_title` runs a screen
// handler that way); the rule counts under "rules without V0" (docs/K8_PLAN.md section 1) and the screen's walk proves it in place. Note for the screen's
// writer: the game applies this gate before its exit-row test (the row of `mode_unlocked_count - 1`, item 0x20).
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

// The item word of a row: the game's item numbers start at 0x28 and a row that comes after a locked mode skips it, so row r shows the (r+1)-th mode
// whose `mode_unlocked` flag is set. The game reads the flags as a run of the slot's bytes from `mode_unlocked` on (the seven flags, the unlocked count,
// the course flags, ...): a row past the last mode reads those, and so does this.
std::uint32_t mode_list_item(const Record& record, std::int32_t row);

// The two groups of cars the gate asks about: cars 0, 3, 6, 9, 12 and 15 (First), and cars 1, 4, 7, 10, 13 and 16 (Second).
enum class CarGroup { First, Second };

// True when one car of the group is won or better (state 2 or more, as a signed byte).
bool car_group_reached(const Record& record, CarGroup group);

enum class ModeGate { Open, ShutByGroup0, ShutByGroup1 };

struct ModeGateResult {
  ModeGate gate = ModeGate::Open;
  std::uint32_t item = 0;  // the item the list moves to when shut (the screen shows its notice); the given item when open
};

// Items 0x2A, 0x2C and 0x27 need the first group reached and shut the list to item 0x27 otherwise; items 0x2D and 0x31 need the second and shut it to 0x31.
ModeGateResult mode_list_gate(const Record& record, std::uint32_t item);

}  // namespace kamata::career
