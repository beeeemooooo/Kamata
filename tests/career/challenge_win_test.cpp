// The won Duel's and the won Eat It race's career gains (`0x26D890` state 0xC, `0x2730A8` state 0xD): wins saturate, the Duel's bests keep the game's quirk, a class is won only from "available", the fifth
// challenge opens after the first four, the sixth mode opens once, the car is claimed, the Eat It flags and cars.
#include <cstdint>
#include <cstdio>

#include "career/rules/challenge_win.h"
#include "check.h"

int g_failures = 0;

int main() {
  namespace career = kamata::career;
  using career::ChallengeState;
  {
    career::Record r{};
    r.challenge_wins[2] = 98;
    career::addChallengeWin(r, 2);
    career::addChallengeWin(r, 2);
    CHECK(r.challenge_wins[2] == 99);
  }
  {
    career::Record r{};
    r.mode1_best[1] = {60000, 200000};
    auto b = career::storeDuelBests(r, 1, 59000, 190000);
    CHECK(b.lapStored && r.mode1_best[1].best_lap == 59000 && r.mode1_best[1].best_total == 190000);
    b = career::storeDuelBests(r, 1, 59500, 100000);   // a slower lap: the lap stays; the lap is below the stored total, so the total becomes the race's time
    CHECK(!b.lapStored && r.mode1_best[1].best_lap == 59000 && r.mode1_best[1].best_total == 100000);
    r.mode1_best[1] = {60000, 50000};
    b = career::storeDuelBests(r, 1, 55000, 180000);   // the lap is not below the stored total: the total stays
    CHECK(b.lapStored && r.mode1_best[1].best_total == 50000);
  }
  {
    career::Record r{};
    r.challenge_state = {ChallengeState::Won, ChallengeState::Won, ChallengeState::Won, ChallengeState::Available, ChallengeState::NoRivalBeaten};
    CHECK(!career::winChallengeClass(r, 4, 4));   // not available: nothing changes
    CHECK(r.done_flags_b[7] == 0);
    CHECK(career::winChallengeClass(r, 3, 3));
    CHECK(r.challenge_state[3] == ChallengeState::Won && r.done_flags_b[6] == 1);
    CHECK(career::openLastChallenge(r));
    CHECK(r.challenge_state[4] == ChallengeState::Available && r.challenge_open_count == 1);
    CHECK(!career::openLastChallenge(r));   // the sum is 14 now
  }
  {
    career::Record r{};
    CHECK(career::openSixthMode(r));
    CHECK(r.mode_unlocked[5] == 1 && r.mode_unlocked_count == 1);
    CHECK(!career::openSixthMode(r));
    CHECK(r.mode_unlocked_count == 1);
    career::claimChallengeCar(r, 2);
    CHECK(r.new_car_notice == 1 && r.selected_car == 0x14 && r.car_state[0x14] == career::CarState::Won);
  }
  {
    career::Record r{};
    r.special_wins = 99;
    career::recordEatItWin(r);
    CHECK(r.special_wins == 99 && r.done_flags_a[7] == 1);
    for (int car = 23; car <= 26; ++car) CHECK(r.car_state[static_cast<std::size_t>(car)] == career::CarState::Won);
    CHECK(r.car_state[22] == career::CarState::Locked);
  }
  if (g_failures == 0) std::printf("challenge win: ok\n");
  return g_failures == 0 ? 0 : 1;
}
