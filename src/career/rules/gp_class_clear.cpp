#include "career/rules/gp_class_clear.h"

#include <algorithm>

namespace kamata::career {

namespace {

constexpr std::size_t kMaxClass = 5;
constexpr int kWinCap = 99;
constexpr std::size_t kFourthClassCourse = 13, kFourthClassFirstCourse = 6;

int sumOf(const RoundPlaces& places) {
  int sum = 0;
  for (const std::int16_t place : places) sum += place;
  return sum;
}

bool validClass(int grand_prix_class) { return 0 <= grand_prix_class && static_cast<std::size_t>(grand_prix_class) <= kMaxClass; }

}  // namespace

void recordClassWin(Record& record, int grand_prix_class, const RoundPlaces& places, bool retried) {
  if (!validClass(grand_prix_class)) return;
  const std::size_t c = static_cast<std::size_t>(grand_prix_class);
  std::uint8_t& wins = record.gp_wins[c];
  wins = static_cast<std::uint8_t>(wins + (wins < kWinCap ? 1 : 0));
  if ((sumOf(places) == 0 || (grand_prix_class == 4 && places[0] == 0)) && !retried) record.gp_perfect[c] = 1;
}

NewCar claimNewCar(Record& record, int grand_prix_class) {
  const std::size_t car = static_cast<std::size_t>(static_cast<std::uint16_t>(record.selected_car));
  if (record.new_car_notice != 0 || car >= record.car_state.size() || static_cast<std::uint8_t>(record.car_state[car]) >= static_cast<std::uint8_t>(CarState::Won)) return NewCar::None;
  record.new_car_notice = 1;
  record.car_state[car] = CarState::Won;
  if (grand_prix_class == 0) {
    if (record.emblem_unlock_level == 0) record.emblem_unlock_level = 1;
    if (car + 1 < record.car_state.size() && record.car_state[car + 1] == CarState::Locked) record.car_state[car + 1] = CarState::Available;
  }
  if (grand_prix_class == 4) {
    record.emblem_unlock_level = 2;
    return NewCar::Fourth;
  }
  return NewCar::Standard;
}

void unlockCoursesOfClass(Record& record, int grand_prix_class) {
  if (grand_prix_class == 3) {
    for (std::size_t i = 7; i <= 12; ++i) record.course_unlocked[i] = 1;
    record.course_unlocked_count = static_cast<std::uint8_t>(record.course_unlocked_count + 6);
  } else if (grand_prix_class == 1 || grand_prix_class == 2) {
    record.course_unlocked[static_cast<std::size_t>(grand_prix_class) - 1] = 1;
    record.course_unlocked_count = static_cast<std::uint8_t>(record.course_unlocked_count + 1);
  } else if (grand_prix_class == 4) {
    record.course_unlocked[kFourthClassCourse] = 1;
    record.course_unlocked_count = static_cast<std::uint8_t>(record.course_unlocked_count + 2);
    record.course_unlocked[kFourthClassFirstCourse] = 1;
  }
}

ChanceBonus chancesOfClass(int grand_prix_class, const RoundPlaces& places, bool retried) {
  ChanceBonus out;
  switch (grand_prix_class) {
    case 0:
    case 1:
    case 3:
      for (const std::int16_t place : places)
        if (place < 4) out.first += 4 - place;
      if (sumOf(places) == 0 && !retried) {
        out.second = 5;
        out.has_second = true;
      }
      break;
    case 2: out.first = retried ? 0xF : 0x14; break;
    case 4: out.first = places[0] != 0 ? 0 : 10; break;
    case 5: out.first = places[0] != 0 ? 0 : 0x14; break;
    default: break;
  }
  return out;
}

void advanceProgress(Record& record) {
  record.gp_progress = static_cast<std::int8_t>(record.gp_progress + 1);
  if (record.gp_progress == 1 || (record.gp_progress == 5 && record.difficulty == 2)) record.gp_milestones = static_cast<std::int8_t>(record.gp_milestones + 1);
}

ClassClearPlan clearClass(Record& record, int grand_prix_class, const RoundPlaces& places, bool retried) {
  ClassClearPlan plan;
  plan.grand_prix_class = grand_prix_class;
  plan.difficulty = record.difficulty;
  recordClassWin(record, grand_prix_class, places, retried);
  plan.new_car = claimNewCar(record, grand_prix_class);
  plan.progress_class = grand_prix_class == record.gp_progress;
  if (!plan.progress_class) return plan;
  if (grand_prix_class == 0) {
    plan.opens = ClassOpens::FirstClass;
  } else {
    unlockCoursesOfClass(record, grand_prix_class);
    plan.opens = grand_prix_class < 4 ? ClassOpens::Middle : grand_prix_class == 4 ? ClassOpens::Fourth : ClassOpens::Nothing;
  }
  plan.chances = chancesOfClass(grand_prix_class, places, retried);
  advanceProgress(record);
  return plan;
}

}  // namespace kamata::career
