#pragma once
// The status report's inline rules (docs/status/k8/ledger-rules.md part 2, row "14 status report"): small decisions the game's dispatcher and its page function make with the drawing, lifted so a unit test can
// check them over made-up values. Pure functions; no state. The rules the career layer already holds (the award queue `career::raise_award`, the packed team colour) are called, not repeated.
#include <cstdint>

namespace kamata::ui::menu::status_rules {

// Which text the new entry's notice shows (state 0, `0x24F868`): a car whose number is 2 modulo 3 and below 18 has its own wording (`true`), every other car the plain one. The car is the record's `selected_car`.
constexpr bool isLetterCar(std::int16_t car) { return car % 3 == 2 && car < 0x12; }

// The page's distance line (`0x24DE90`): the record's career distance in thousands (an unsigned division, as the game does it) is shown with a thousands separator once it reaches a thousand thousands, else as a
// plain figure. The game's third branch (a million thousands, three arguments) cannot be reached after the first test; it is not modelled.
enum class DistanceForm : std::uint8_t {
  Plain,       // below 1,000 thousands: the format with no argument (the game passes none: a leftover register is printed, assumed to be the thousands)
  Separated,   // 1,000 thousands or more: `a` groups of a thousand thousands, `b` the remainder in thousands
};
struct DistanceLine {
  DistanceForm form = DistanceForm::Plain;
  std::int32_t whole = 0;   // the distance in thousands
  std::int32_t a = 0;
  std::int32_t b = 0;
};
constexpr DistanceLine distanceLine(std::uint32_t careerDistance) {
  const std::int32_t whole = static_cast<std::int32_t>(careerDistance / 1000u);
  DistanceLine line;
  line.whole = whole;
  if (whole >= 1000) {
    line.form = DistanceForm::Separated;
    line.a = whole / 1000;
    line.b = whole % 1000;
  }
  return line;
}

// The award the page queues when it is first shown (`0x24FB88`): kind 0x3A, when the award list is empty.
inline constexpr std::int32_t kAwardStatusShown = 0x3A;
constexpr bool queuesStatusAward(std::uint32_t eventLogCount) { return eventLogCount == 0; }

// Which award the page shows after a press (state 4): the timer steps from -2 and -1 (the two fixed texts) through the award list's entries 1.. (each shows its kind) until the entry before the count is passed, then
// the page ends. `step` is the timer after its increment (0 is skipped to 1); the result says what to do.
enum class AwardStep : std::uint8_t { FixedText, ShowEntry, End };
constexpr AwardStep awardStep(std::int32_t step, std::uint32_t eventLogCount) {
  if (step == -2 || step == -1) return AwardStep::FixedText;
  return static_cast<std::int32_t>(eventLogCount) == step - 1 ? AwardStep::End : AwardStep::ShowEntry;
}

}  // namespace kamata::ui::menu::status_rules
