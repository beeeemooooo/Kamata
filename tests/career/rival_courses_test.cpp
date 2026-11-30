// The rival courses a Time Attack total record beats: a matching course is marked beaten and raises the rival's state; "available" opens a challenge and, once, the mode list's second mode.
#include <cstdint>
#include <cstdio>

#include "career/rules/rival_courses.h"
#include "check.h"

int g_failures = 0;

int main() {
  namespace career = kamata::career;
  {
    career::Record r{};
    r.rival_course[0 + 2 * 1] = 5;   // class 0, rival 1
    CHECK(!career::beatRivalCourse(r, 0, 1, 4));   // another course: nothing changes
    CHECK(r.rival_course[2] == 5 && r.challenge_state[1] == career::ChallengeState::NoRivalBeaten);
    CHECK(!career::beatRivalCourse(r, 1, 1, 5));   // the other class's slot holds another course
    CHECK(career::beatRivalCourse(r, 0, 1, 5));
    CHECK(r.rival_course[2] == 0xFF && r.challenge_state[1] == career::ChallengeState::OneRivalBeaten);
    CHECK(!career::beatRivalCourse(r, 0, 1, 5));   // beaten once only
    CHECK(!career::beatRivalCourse(r, 2, 1, 5));   // only the first two classes have rival courses
    CHECK(!career::beatRivalCourse(r, 0, 4, 5));   // only four rivals
  }
  {
    career::Record r{};
    r.rival_course[1] = 3;   // class 1, rival 0
    r.challenge_state[0] = career::ChallengeState::OneRivalBeaten;
    CHECK(career::beatRivalCourse(r, 1, 0, 3));
    CHECK(r.challenge_state[0] == career::ChallengeState::Available);
    CHECK(career::openRivalChallenge(r, 0));
    CHECK(r.challenge_open_count == 1 && r.mode_unlocked[1] == 1 && r.mode_unlocked_count == 1);
    r.challenge_state[2] = career::ChallengeState::Available;
    CHECK(career::openRivalChallenge(r, 2));   // the mode is unlocked already: its count stays
    CHECK(r.challenge_open_count == 2 && r.mode_unlocked_count == 1);
    CHECK(!career::openRivalChallenge(r, 3));  // not available
    CHECK(!career::openRivalChallenge(r, 4));
  }
  if (g_failures == 0) std::printf("rival courses: ok\n");
  return g_failures == 0 ? 0 : 1;
}
