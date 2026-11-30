#include "host/career_presets.h"

#include <algorithm>

#include "career/rules/gp_class_clear.h"

namespace kamata::host {
namespace {

// The music list's size word as the career distance leaves it (`career::add_race_distance`, the game's `0x24D008`): 13 past 250,000, 14 past 1,500,000 (the new record's 10 below). The presets' distances are past them.
constexpr std::uint32_t kListAfter250k = 13, kListAfter1500k = 14;
constexpr int kClassesBeforeEnding = 4;   // the classes the "ending" preset has passed: 0 to 3
constexpr std::size_t kStandardCars = 18;  // the six groups of three the Grand Prix lists (cars 0x12 on are the special ones)

void unlockMost(career::Record& r, std::size_t modes, std::size_t courses, std::size_t availableCars, std::size_t wonCars) {
  for (std::size_t i = 0; i < modes; ++i) r.mode_unlocked[i] = 1;
  for (std::size_t i = 0; i < courses; ++i) r.course_unlocked[i] = 1;
  for (std::size_t i = 0; i < availableCars; ++i) r.car_state[i] = career::CarState::Available;
  for (std::size_t i = r.car_state.size() - wonCars; i < r.car_state.size(); ++i) r.car_state[i] = career::CarState::Won;
}

}  // namespace

core::Outcome<career::Record> makePresetRecord(CareerPreset preset, const career::RecordDefaults& defaults) {
  using Result = core::Outcome<career::Record>;
  // Empty defaults are a record the game cannot make: every field the initialiser writes would be zero (playtest 3: the music list's `list_unlock_level` 0, so the course card offered ALL and RANDOM and no track).
  const bool known = std::any_of(defaults.written.begin(), defaults.written.end(), [](const auto& mask) { return std::any_of(mask.begin(), mask.end(), [](std::uint8_t b) { return b != 0; }); });
  if (!known) return Result::failure("a career preset needs the game's new-record defaults (the initialiser 0x27A3E8 read from the executable); these are empty");
  const std::string name = presetName(preset);
  auto made = career::make_new_record(defaults, career::NewEntry{name, name, preset == CareerPreset::New ? std::int8_t{0} : std::int8_t{1}});
  if (!made.ok()) return made;
  career::Record r = made.value;
  if (preset == CareerPreset::MidCareer) {
    r.gp_progress = 2;
    r.gp_milestones = 1;
    r.career_distance = 300000;
    r.race_count = 12;
    r.gp_wins = {2, 1, 0, 0, 0, 0};
    r.challenge_wins = {1, 0, 0, 0, 0};
    unlockMost(r, 4, 9, 10, 2);
    r.list_unlock_level = kListAfter250k;
    for (std::size_t i = 0; i < 12; ++i) r.history[i] = career::HistoryEntry{static_cast<std::uint8_t>(i % 3), static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i % 14), 0, 90000u + 100u * static_cast<std::uint32_t>(i), 30000u};
  } else if (preset == CareerPreset::BeforeEnding) {
    // Classes 0 to 3 passed in order with four first places, each through the career's own steps of the class clear (the results' `0x26C030`): the win, the car the first win of a series claims (the
    // series' first car, as if chosen; the notice shown), the courses the class opens and the progress. Progress 4 and milestones 1 at difficulty 1: the class list has two rows and EXTRA's fourth class (class 4,
    // one round) is open; passing it raises the progress to 5, which sends the Grand Prix to the ending (docs/status/k8/ending.md 1).
    for (int c = 0; c < kClassesBeforeEnding; ++c) {
      career::recordClassWin(r, c, career::RoundPlaces{}, false);
      r.selected_car = static_cast<std::int16_t>(3 * c);
      career::claimNewCar(r, c);
      r.new_car_notice = 0;
      career::unlockCoursesOfClass(r, c);
      career::advanceProgress(r);
    }
    // The cars the points of four classes buy (`career::take_points_to_unlock`): every standard car at least available. Class 4's car list holds only the third car of each group, and only when it is
    // available or won (`0x2694D0`): with them locked the list is empty and the game's car select never settles (observed in the oracle run k8-end-probe2).
    for (std::size_t i = 0; i < kStandardCars; ++i)
      if (r.car_state[i] == career::CarState::Locked) r.car_state[i] = career::CarState::Available;
    r.career_distance = 200000;
    r.race_count = 4 * kClassesBeforeEnding;
  } else if (preset == CareerPreset::EverythingUnlocked) {
    r.gp_progress = 5;
    r.gp_milestones = 2;
    r.career_distance = 1600000;
    r.race_count = 99;
    r.gp_wins.fill(3);
    r.gp_perfect.fill(1);
    r.challenge_wins.fill(2);
    r.special_wins = 1;
    unlockMost(r, 7, 14, 18, 9);
    // The cars a class win claims (`claimNewCar`, state 2): those of the first two groups (cars 3 i and 3 i + 1), which open the Time Attack, the Free Run and the Duel and the modes after them (the mode list's
    // gate `career::mode_list_gate`; playtest 3: the preset left them locked).
    for (std::size_t i = 0; i < 6; ++i) r.car_state[3 * i] = r.car_state[3 * i + 1] = career::CarState::Won;
    r.list_unlock_level = kListAfter1500k;
    r.challenge_state.fill(career::ChallengeState::Won);
  }
  // The stored counts equal what the flags give (SAVE.md 4.3): made from the flags last, whatever the defaults had set.
  r.mode_unlocked_count = static_cast<std::uint8_t>(1 + std::count_if(r.mode_unlocked.begin(), r.mode_unlocked.end(), [](std::uint8_t f) { return f != 0; }));
  r.course_unlocked_count = static_cast<std::uint8_t>(std::count_if(r.course_unlocked.begin(), r.course_unlocked.end(), [](std::uint8_t f) { return f != 0; }));
  r.challenge_open_count = static_cast<std::uint8_t>(std::count_if(r.challenge_state.begin(), r.challenge_state.end(), [](career::ChallengeState s) { return static_cast<std::uint8_t>(s) > 1; }));
  return Result::success(std::move(r));
}

std::string presetName(CareerPreset preset) {
  switch (preset) {
    case CareerPreset::New: return "new";
    case CareerPreset::MidCareer: return "mid";
    case CareerPreset::EverythingUnlocked: return "all";
    case CareerPreset::BeforeEnding: return "ending";
  }
  return "new";
}

std::vector<CareerPreset> allPresets() { return {CareerPreset::New, CareerPreset::MidCareer, CareerPreset::EverythingUnlocked, CareerPreset::BeforeEnding}; }

}  // namespace kamata::host
