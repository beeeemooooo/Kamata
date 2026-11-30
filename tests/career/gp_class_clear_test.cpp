// What a passed last round of a Grand Prix class gives the career: the win count and its cap, the perfect flag, the car of a first win, the courses a class opens, the chances the places are worth, the progress.
#include <cstdint>
#include <cstdio>

#include "career/rules/gp_class_clear.h"
#include "check.h"

int g_failures = 0;

int main() {
  namespace career = kamata::career;
  using career::CarState;
  {   // the win count saturates at 99; the perfect flag needs all four places first (or the fourth class's only one) and no retry
    career::Record r{};
    r.gp_wins[1] = 98;
    career::recordClassWin(r, 1, {0, 0, 0, 0}, false);
    CHECK(r.gp_wins[1] == 99 && r.gp_perfect[1] == 1);
    career::recordClassWin(r, 1, {0, 0, 0, 0}, false);
    CHECK(r.gp_wins[1] == 99);
    career::recordClassWin(r, 2, {0, 0, 0, 1}, false);
    CHECK(r.gp_wins[2] == 1 && r.gp_perfect[2] == 0);
    career::recordClassWin(r, 0, {0, 0, 0, 0}, true);   // a retry spoils it
    CHECK(r.gp_perfect[0] == 0);
    career::recordClassWin(r, 4, {0, 5, 5, 5}, false);   // the fourth class has one round
    CHECK(r.gp_perfect[4] == 1);
    career::recordClassWin(r, 9, {0, 0, 0, 0}, false);   // no such class: nothing
  }
  {   // the first win of a series gives the selected car; class 0 also opens the next car and the first emblem level
    career::Record r{};
    r.selected_car = 3;
    CHECK(career::claimNewCar(r, 0) == career::NewCar::Standard);
    CHECK(r.new_car_notice == 1 && r.car_state[3] == CarState::Won && r.car_state[4] == CarState::Available && r.emblem_unlock_level == 1);
    CHECK(career::claimNewCar(r, 0) == career::NewCar::None);   // the notice is up
    career::Record f{};
    f.selected_car = 5;
    CHECK(career::claimNewCar(f, 4) == career::NewCar::Fourth);
    CHECK(f.emblem_unlock_level == 2 && f.car_state[5] == CarState::Won && f.car_state[6] == CarState::Locked);
    career::Record w{};
    w.selected_car = 2;
    w.car_state[2] = CarState::Won;
    CHECK(career::claimNewCar(w, 1) == career::NewCar::None);   // already won
  }
  {   // the courses a class opens
    career::Record r{};
    career::unlockCoursesOfClass(r, 3);
    CHECK(r.course_unlocked[6] == 0 && r.course_unlocked[7] == 1 && r.course_unlocked[12] == 1 && r.course_unlocked[13] == 0 && r.course_unlocked_count == 6);
    career::unlockCoursesOfClass(r, 2);
    CHECK(r.course_unlocked[1] == 1 && r.course_unlocked_count == 7);
    career::unlockCoursesOfClass(r, 4);
    CHECK(r.course_unlocked[13] == 1 && r.course_unlocked[6] == 1 && r.course_unlocked_count == 9);
    career::unlockCoursesOfClass(r, 0);   // the first class opens nothing here
    CHECK(r.course_unlocked_count == 9);
  }
  {   // the chances
    auto c = career::chancesOfClass(0, {0, 0, 0, 0}, false);
    CHECK(c.first == 16 && c.has_second && c.second == 5);
    c = career::chancesOfClass(0, {0, 1, 2, 3}, false);
    CHECK(c.first == 4 + 3 + 2 + 1 && !c.has_second);
    c = career::chancesOfClass(1, {0, 0, 0, 0}, true);
    CHECK(c.first == 16 && !c.has_second);
    c = career::chancesOfClass(0, {4, 5, 0, 0}, false);   // a place of 4 or below gives nothing
    CHECK(c.first == 8);
    CHECK(career::chancesOfClass(2, {}, false).first == 0x14 && career::chancesOfClass(2, {}, true).first == 0xF);
    CHECK(career::chancesOfClass(4, {0, 0, 0, 0}, false).first == 10 && career::chancesOfClass(4, {1, 0, 0, 0}, false).first == 0);
    CHECK(career::chancesOfClass(5, {0, 0, 0, 0}, false).first == 0x14 && career::chancesOfClass(5, {2, 0, 0, 0}, false).first == 0);
  }
  {   // the progress and the milestones
    career::Record r{};
    career::advanceProgress(r);
    CHECK(r.gp_progress == 1 && r.gp_milestones == 1);
    career::advanceProgress(r);
    CHECK(r.gp_progress == 2 && r.gp_milestones == 1);
    career::Record h{};
    h.gp_progress = 4;
    h.difficulty = 2;
    career::advanceProgress(h);
    CHECK(h.gp_progress == 5 && h.gp_milestones == 1);   // the hardest difficulty's fifth class counts too
    career::Record n{};
    n.gp_progress = 4;
    n.difficulty = 1;
    career::advanceProgress(n);
    CHECK(n.gp_progress == 5 && n.gp_milestones == 0);
  }
  if (g_failures == 0) std::printf("gp class clear: ok\n");
  return g_failures == 0 ? 0 : 1;
}
