#include "career/rules/challenge_win.h"

#include <cstddef>

namespace kamata::career {

namespace {

constexpr std::uint8_t kWinsCeiling = 99;
constexpr int kAllButLastWon = 12;            // four classes won (3 each) and the fifth with no rival beaten (0)
constexpr std::size_t kSixthMode = 5;         // `mode_unlocked[5]` (0x1E2D1A5)
constexpr int kChallengeCarFirst = 0x12;      // the opponents' cars 18 to 21
constexpr std::size_t kEventDoneFirst = 3;    // `done_flags_b[3 + opponent]`
constexpr std::size_t kEatItDone = 7;         // `done_flags_a[7]` (0x1E2F32F)
constexpr std::size_t kEatItCars[] = {26, 23, 24, 25};   // in the game's order of stores (0x1E2D1E2, 0x1E2D1DF, 0x1E2D1E0, 0x1E2D1E1)

std::size_t index(int value) { return static_cast<std::size_t>(value); }

void raiseCount(std::uint8_t& count) {
  if (count < kWinsCeiling) count = static_cast<std::uint8_t>(count + 1);
}

}  // namespace

void addChallengeWin(Record& record, int opponent) { raiseCount(record.challenge_wins.at(index(opponent))); }

DuelBests storeDuelBests(Record& record, int opponent, std::int32_t bestLap, std::uint32_t raceTime) {
  LapAndTotal& best = record.mode1_best.at(index(opponent));
  DuelBests out;
  if (bestLap < static_cast<std::int32_t>(best.best_lap)) {
    best.best_lap = static_cast<std::uint32_t>(bestLap);
    out.lapStored = true;
  }
  if (bestLap < static_cast<std::int32_t>(best.best_total)) best.best_total = raceTime;   // the quirk: the best lap against the total
  return out;
}

bool winChallengeClass(Record& record, int challenge_class, int opponent) {
  ChallengeState& state = record.challenge_state.at(index(challenge_class));
  if (state != ChallengeState::Available) return false;
  record.done_flags_b.at(kEventDoneFirst + index(opponent)) = 1;
  state = ChallengeState::Won;
  return true;
}

bool openLastChallenge(Record& record) {
  int sum = 0;
  for (const ChallengeState state : record.challenge_state) sum += static_cast<int>(state);
  if (sum != kAllButLastWon) return false;
  record.challenge_open_count = static_cast<std::uint8_t>(record.challenge_open_count + 1);
  record.challenge_state[index(kFifthOpponent)] = ChallengeState::Available;
  return true;
}

bool openSixthMode(Record& record) {
  if (record.mode_unlocked[kSixthMode] != 0) return false;
  record.mode_unlocked[kSixthMode] = 1;
  record.mode_unlocked_count = static_cast<std::uint8_t>(record.mode_unlocked_count + 1);
  return true;
}

void claimChallengeCar(Record& record, int opponent) {
  record.new_car_notice = 1;
  record.selected_car = static_cast<std::int16_t>(opponent + kChallengeCarFirst);
  record.car_state.at(index(kChallengeCarFirst + opponent)) = CarState::Won;
}

void recordEatItWin(Record& record) {
  record.done_flags_a[kEatItDone] = 1;
  raiseCount(record.special_wins);
  for (const std::size_t car : kEatItCars) record.car_state[car] = CarState::Won;
}

}  // namespace kamata::career
