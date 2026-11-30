#pragma once
// 0x204170, the second entry of 0x204018, over the car and the race record: a car's countdown slot and the beeps it gives (countdown_beep.h has the
// arithmetic and the roles). The slot is one of the race's: the world record keeps a count for each of the two players and, after them, the flag the
// beeps alternate with, and the car's variant indexes them as one run (the original indexes it unchecked; ours stops before the first callee for a
// variant beyond the run and says so).
//
// The functions of the tree it calls are the members of `Callees`, in the order called:
//   setRecordWord(index, value)   0x255E68   stores `value` in a word of the record that the index-th entry of a table of the game's names; the car's
//                                            pad word is the index (the original's use of it, its role unconfirmed), the value 0 at the start and 1
//                                            when the slot counts
//   requestSound(sound)           0x2A0A50   asks for a sound (the other two arguments are the game's constants 0xFFFF and 0)
// The car is const because the stage stores nothing in it; a callee may write it and the race, so the stage reads both again after a callee
// (simstate.md 7.3): the adapter reloads them in place. The one value kept across a callee is the slot's count before it was cleared, as the
// original keeps it in a register (7.3.1 a: deliberate and faithful).
#include <cstdint>
#include <optional>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/countdown_beep.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"

namespace kamata::sim {

enum class CountdownOutcome { Done, SlotOutsideRace };

namespace countdown_detail {

inline constexpr std::uint32_t kBeepFlagIndex = 2;  // the run of slots: the two players' counts, then the beep flag

inline std::uint32_t& slotOf(Race& race, std::uint32_t index) { return index == kBeepFlagIndex ? race.beepFlag : race.countdownSlots[index]; }

}  // namespace countdown_detail

template <class Callees>
CountdownOutcome stepCarCountdown(const Car& car, const CarBody& body, Race& race, Callees&& callees) {
  using namespace countdown_detail;
  const std::uint32_t index = body.variant;
  if (kBeepFlagIndex < index) return CountdownOutcome::SlotOutsideRace;
  callees.setRecordWord(car.padWord, 0);
  const std::int32_t before = static_cast<std::int32_t>(slotOf(race, index));  // kept across the second callee, as the original keeps it
  slotOf(race, index) = 0;
  if (!countdownRuns(raceModeOf(race), race.timeLimit)) return CountdownOutcome::Done;
  if (countdownAdvances(static_cast<std::int16_t>(car.movingAlong), static_cast<std::int32_t>(car.facingAlong), static_cast<std::int32_t>(race.reverse),
                        race.gameMode)) {
    callees.setRecordWord(car.padWord, 1);
    slotOf(race, index) = static_cast<std::uint32_t>(before) + 1u;
  }
  if (!countdownLooksForBeep(raceModeOf(race), static_cast<std::int32_t>(race.silence), race.gameMode)) return CountdownOutcome::Done;
  const std::optional<Beep> beep = countdownBeep(static_cast<std::int32_t>(slotOf(race, index)), static_cast<std::int32_t>(race.beepFlag));
  if (!beep) return CountdownOutcome::Done;
  callees.requestSound(beep->sound);
  race.beepFlag = static_cast<std::uint32_t>(beep->flag);
  return CountdownOutcome::Done;
}

}  // namespace kamata::sim
