#pragma once
// 0x2289F8 over the status records of the players (player_status_record.h): the step of each slot, once a tick, and then the fade of the light trails (0x229168),
// which the original jumps into. The levels' helpers are status_slot.h; a slot is the members of the status record that 0x203DF0 and 0x205E90 write and this
// function reads (the mode, the held and rising flags, the catch-up flag as `pulsing`) and its own six levels, counter and amount, stepped in place.
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "core/convert.h"
#include "sim/player_status_record.h"
#include "sim/status_slot.h"

namespace kamata::sim {

// One slot of the table (the members of the record that make it: the mode is `following`, the flags are `levelFlag` (held), `bitFlag` (the fifth level
// rises) and `catchUp` (the counter runs and the sixth level swings with it), the levels are `slotFirst` to `slotSixth`, then `slotCounter` and
// `slotAmount`; the levels are named in the order the code first meets them, not in the order they lie in memory). `ceiling` is the value the slot's index looks up.
inline void stepStatusSlot(PlayerStatus& slot, float ceiling) {
  const float share = ceiling * kStatusAmountShare;
  const bool held = slot.levelFlag != 0, rising = slot.bitFlag != 0, pulsing = slot.catchUp != 0;
  if (slot.following == 0 || slot.following == 1) {
    if (slot.slotFirst != 0) slot.slotFirst = core::addWrapped(slot.slotFirst, -kStatusLevelStep);
    else slot.slotAmount = slot.slotAmount - share;
    slot.slotSecond = core::addWrapped(slot.slotSecond, slot.following == 0 ? -kStatusLevelStep : kStatusLevelStep);
  } else if (slot.following == 2) {
    if (slot.slotAmount < ceiling) slot.slotAmount = slot.slotAmount + share;
    else slot.slotFirst = core::addWrapped(slot.slotFirst, kStatusLevelStep);
    slot.slotSecond = core::addWrapped(slot.slotSecond, kStatusLevelStep);
  }
  if (held) {
    slot.slotThird = core::addWrapped(slot.slotThird, kStatusLevelStep);
    slot.slotFourth = core::addWrapped(slot.slotFourth, kStatusLevelStep);
  } else if (slot.following == 0) {
    slot.slotThird = core::addWrapped(slot.slotThird, -kStatusLevelStep);
    slot.slotFourth = core::addWrapped(slot.slotFourth, -kStatusLevelStep);
  } else {
    slot.slotThird = statusLevelTowardRest(slot.slotThird);
    slot.slotFourth = core::addWrapped(slot.slotFourth, -kStatusLevelStep);
  }
  slot.slotFifth = core::addWrapped(slot.slotFifth, rising ? kStatusLevelStep : -kStatusLevelStep);
  slot.slotCounter = pulsing ? core::addWrapped(slot.slotCounter, 1) : 0;
  slot.slotSixth = core::addWrapped(slot.slotSixth, (slot.slotCounter & kStatusPulseMask) == 0 ? -kStatusPulseStep : kStatusPulseStep);
  slot.slotFirst = clampStatusLevel(slot.slotFirst);
  slot.slotSecond = clampStatusLevel(slot.slotSecond);
  slot.slotThird = clampStatusLevel(slot.slotThird);
  slot.slotFourth = clampStatusLevel(slot.slotFourth);
  slot.slotFifth = clampStatusLevel(slot.slotFifth);
  slot.slotSixth = clampStatusLevel(slot.slotSixth);
  if (slot.slotAmount < 0.0f) slot.slotAmount = 0.0f;
  else if (ceiling < slot.slotAmount) slot.slotAmount = ceiling;
}

// 0x2288F8, one record of its loop (playtest 4: the status report's turntable calls it at the path's frame 0, with the first three flag bytes of the record set from the path): the levels the record's mode and
// flags start from. Mode 0 starts the amount, the first and the second level at 0; mode 1 the amount and the first at 0 and the second at 0xFF; mode 2 the amount at the ceiling and both levels at 0xFF; another
// mode leaves them. A held record starts the third and fourth levels at 0xFF; else the third at 0 (mode 0) or 0x30 and the fourth at 0. The fifth is 0xFF when its flag is set, else 0; the sixth and the counter 0.
inline void resetStatusSlot(PlayerStatus& slot, float ceiling) {
  if (slot.following == 0) {
    slot.slotAmount = 0.0f;
    slot.slotFirst = 0;
    slot.slotSecond = 0;
  } else if (slot.following == 1) {
    slot.slotAmount = 0.0f;
    slot.slotFirst = 0;
    slot.slotSecond = kStatusLevelMax;
  } else if (slot.following == 2) {
    slot.slotAmount = ceiling;
    slot.slotFirst = kStatusLevelMax;
    slot.slotSecond = kStatusLevelMax;
  }
  if (slot.levelFlag != 0) {
    slot.slotThird = kStatusLevelMax;
    slot.slotFourth = kStatusLevelMax;
  } else {
    slot.slotThird = slot.following == 0 ? 0 : kStatusLevelRest;
    slot.slotFourth = 0;
  }
  slot.slotFifth = slot.bitFlag != 0 ? kStatusLevelMax : 0;
  slot.slotSixth = 0;
  slot.slotCounter = 0;
}

// 0x2289F8. `statusAt(i)` is the lvalue reference to the status record of slot `i` (a record of the table, simstate.md 7.1; the list ends at the first
// record with a negative index, so only the records up to it are asked for), `ceilingOf(index)` the lookup of the slot's ceiling in the game's table
// (simstate.md 7.7), and `fadeTrails()` the callee the original jumps into last: the stage returns what it returns.
template <class StatusAt, class CeilingOf, class FadeTrails>
auto stepStatusSlots(StatusAt&& statusAt, CeilingOf&& ceilingOf, FadeTrails&& fadeTrails) -> std::invoke_result_t<FadeTrails> {
  for (std::int32_t i = 0; i < kStatusSlotsMax; ++i) {
    PlayerStatus& status = statusAt(static_cast<std::uint32_t>(i));
    if (status.index < 0) break;
    stepStatusSlot(status, ceilingOf(status.index));
  }
  return fadeTrails();
}

}  // namespace kamata::sim
