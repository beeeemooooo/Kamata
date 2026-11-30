// The status report's lifted rules over made-up values (no trace, no executable).
#include <cstdio>

#include "check.h"
#include "ui/menu/screens/status_report/status_rules.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu::status_rules;

void letter_car() {
  CHECK(isLetterCar(2) && isLetterCar(5) && isLetterCar(17));   // 2 modulo 3, below 18
  CHECK(!isLetterCar(20));                                        // 2 modulo 3 but not below 18
  CHECK(!isLetterCar(0) && !isLetterCar(1) && !isLetterCar(3));
  CHECK(!isLetterCar(-1));                                        // the game's signed remainder is -1 here
}

void distance() {
  CHECK(distanceLine(0).form == DistanceForm::Plain);
  CHECK(distanceLine(999999).form == DistanceForm::Plain && distanceLine(999999).whole == 999);
  const DistanceLine at = distanceLine(1000000);
  CHECK(at.form == DistanceForm::Separated && at.whole == 1000 && at.a == 1 && at.b == 0);
  const DistanceLine more = distanceLine(12345678);
  CHECK(more.form == DistanceForm::Separated && more.whole == 12345 && more.a == 12 && more.b == 345);
  CHECK(distanceLine(0xFFFFFFFFu).whole == 4294967);   // an unsigned division: no negative thousands
}

void award() {
  CHECK(queuesStatusAward(0) && !queuesStatusAward(1) && !queuesStatusAward(28));
  CHECK(awardStep(-2, 0) == AwardStep::FixedText && awardStep(-1, 5) == AwardStep::FixedText);
  CHECK(awardStep(1, 0) == AwardStep::End);      // an empty list: the first step passes the entry before the count
  CHECK(awardStep(1, 3) == AwardStep::ShowEntry && awardStep(3, 3) == AwardStep::ShowEntry);
  CHECK(awardStep(4, 3) == AwardStep::End);
}

}  // namespace

int main() {
  letter_car();
  distance();
  award();
  if (g_failures != 0) {
    std::printf("menu status rules: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("menu status rules: all checks passed\n");
  return 0;
}
