#pragma once
// What the career gains when the last round of a Grand Prix class is passed (rule of the results handler `0x26C030`, state 0xB's decision on NEXT in the last round: round 3, or round 0 of class 4; K8 U6): the win and
// the perfect flag, the car the first win of a series gives, the courses a class opens, the chances the places are worth and the progress that moves on. Each step is one piece of the game's block, in its order; the
// results screen calls them with the awards (`0x251240`) and the chances helper (`0x273FA8`) between, as the game does.
#include <array>
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

// The places of the four rounds (the halfwords `0x1E2D150` on, 0 the first) as the game keeps them in the save block's prefix.
using RoundPlaces = std::array<std::int16_t, 4>;

// The class's win count (saturating at 99) and, when the four rounds were won first (or the fourth class's only round) with no retry, its perfect flag.
void recordClassWin(Record& record, int grand_prix_class, const RoundPlaces& places, bool retried);

// The car the first win of a series gives (the notice word `0x8B` is clear and the selected car is locked or only available): which award follows. `Fourth` (the fourth class) also raises the emblem level to 2.
enum class NewCar { None, Standard, Fourth };
NewCar claimNewCar(Record& record, int grand_prix_class);

// The courses a class opens, done only for the class that is the career's progress: class 3 opens the six reverse courses, classes 1 and 2 one course each, the fourth class two and the first courses' flags;
// the count of unlocked courses follows.
void unlockCoursesOfClass(Record& record, int grand_prix_class);

// The chances the class's places are worth, as the arguments of the helper `0x273FA8` in its order: `first` always, `second` (the bonus of five for four first places with no retry) when `has_second`.
struct ChanceBonus {
  int first = 0;
  int second = 0;
  bool has_second = false;
};
ChanceBonus chancesOfClass(int grand_prix_class, const RoundPlaces& places, bool retried);

// The progress moves on (`gp_progress`), and `gp_milestones` with it the first time and at the last class of the hardest difficulty.
void advanceProgress(Record& record);

// The whole block as a plan (D1947 4): the career is changed in the game's order and the plan says what the screen replays around it, the awards and the chances helpers in their places.
// `difficulty` is the one before the progress moved on; `opens` is what the class gave when it was the career's progress (`progress_class`), `chances` follows it.
enum class ClassOpens { Nothing, FirstClass, Middle, Fourth };
struct ClassClearPlan {
  int grand_prix_class = 0;
  int difficulty = 0;
  NewCar new_car = NewCar::None;
  bool progress_class = false;
  ClassOpens opens = ClassOpens::Nothing;
  ChanceBonus chances;
};
ClassClearPlan clearClass(Record& record, int grand_prix_class, const RoundPlaces& places, bool retried);

}  // namespace kamata::career
