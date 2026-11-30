// The pad record's menu words (src/sim/pad_menu_words.h, register D67): hand-worked cases with the values chosen, and a check that the race's pad record kept its size (the words are no part of it). The
// comparison with the game's own function is the V0 case (tests/v0/v0_pad_words.cpp) and with the stock game's menus the trace test (tests/pad_menu_trace_test.cpp).
#include <array>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/pad_driver.h"
#include "sim/pad_menu_words.h"
#include "sim/pad_record.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

constexpr std::uint16_t kStart = 0x800, kCross = 0x40, kCircle = 0x20, kTriangle = 0x10, kSquare = 0x80, kUp = 0x1000, kDown = 0x4000;

void aPressAndARelease() {
  PadMenuWords w;
  stepPadMenuWords(w, kStart | kUp, kUp, 0);
  CHECK(w.pressed == kStart && w.released == 0 && w.repeat == kStart && w.counter == 0);
  CHECK(w.decision == kStart && w.cancel == 0 && w.decisionB == 0 && w.cancelB == 0);
  stepPadMenuWords(w, kUp, kStart | kUp, 0);
  CHECK(w.pressed == 0 && w.released == kStart && w.repeat == 0 && w.counter == 0 && w.decision == 0);
  stepPadMenuWords(w, kUp, kUp, 0);
  CHECK(w.pressed == 0 && w.released == 0 && w.repeat == 0 && w.counter == 1);
}

void theDecisionAndTheCancelAreMaskedEdges() {
  PadMenuWords w;
  stepPadMenuWords(w, kCross, 0, 0);   // 0x40 is the second confirm bit: it is in +0x44's mask 0x840 and alone in +0x48
  CHECK(w.decision == kCross && w.decisionB == kCross && w.cancel == 0);
  stepPadMenuWords(w, kCircle, 0, 0);   // circle is neither
  CHECK(w.decision == 0 && w.decisionB == 0 && w.cancel == 0 && w.pressed == kCircle);
  stepPadMenuWords(w, kTriangle, 0, 0);
  CHECK(w.cancel == kTriangle && w.cancelB == kTriangle && w.decision == 0);
  stepPadMenuWords(w, kSquare, 0, 0);   // the other cancel bit belongs to type 3 alone
  CHECK(w.cancel == 0);
  stepPadMenuWords(w, kSquare, 0, kPadCancelWheelType);
  CHECK(w.cancel == kSquare && w.cancelB == kSquare);
  stepPadMenuWords(w, kTriangle, 0, kPadCancelWheelType);
  CHECK(w.cancel == 0);   // and then the triangle is not the cancel
  stepPadMenuWords(w, kStart | kCross | kTriangle, 0, 1);
  CHECK(w.decision == (kStart | kCross) && w.cancel == kTriangle);
  // A button that is held does not decide again.
  stepPadMenuWords(w, kStart | kCross | kTriangle, kStart | kCross | kTriangle, 1);
  CHECK(w.decision == 0 && w.cancel == 0);
}

// The first repeat comes after 46 unchanged updates, then every 6: the counter reaches 46 (> 45), the word repeats and the counter restarts at 40.
void theRepeatStartsAfterFortySixUpdatesAndThenEverySix() {
  PadMenuWords w;
  stepPadMenuWords(w, kDown, 0, 0);   // the press
  CHECK(w.repeat == kDown && w.counter == 0);
  std::array<int, 3> repeats{};
  int found = 0;
  for (int update = 1; update <= 60 && found < 3; ++update) {
    stepPadMenuWords(w, kDown, kDown, 0);
    if (w.repeat != 0) {
      repeats[static_cast<std::size_t>(found++)] = update;
      CHECK(w.repeat == kDown && w.counter == kPadRepeatRestart && w.pressed == 0);
    } else {
      CHECK(w.repeat == 0);
    }
  }
  CHECK(found == 3 && repeats[0] == 46 && repeats[1] == 52 && repeats[2] == 58);   // 46 unchanged updates after the press, then every 6
  stepPadMenuWords(w, kDown | kUp, kDown, 0);   // a change restarts it
  CHECK(w.counter == 0 && w.repeat == kUp);
}

// A button let go and none held: the counter counts idle updates too, and repeats the zero word (as the original does).
void anIdlePadCountsAndRepeatsNothing() {
  PadMenuWords w;
  for (int i = 0; i < 100; ++i) {
    stepPadMenuWords(w, 0, 0, 0);
    CHECK(w.repeat == 0 && w.pressed == 0 && w.released == 0 && w.decision == 0);
  }
  CHECK(w.counter < 46);
  clearPadMenuWords(w);
  CHECK(w == PadMenuWords{});
}

// The words come from the record `presentPad` made, and a pad that is not plugged in clears them.
void theWordsFollowTheRecord() {
  Pad pad{};
  PadSample sample;
  sample.present = true;
  sample.type = 3;
  PadMenuWords w;
  sample.buttons = kSquare;
  presentPad(pad, sample);
  stepPadMenuWords(w, pad);
  CHECK(w.pressed == kSquare && pad.pressedButtons == w.pressed && w.cancel == kSquare && w.repeat == kSquare);
  sample.buttons = 0;
  presentPad(pad, sample);
  stepPadMenuWords(w, pad);
  CHECK(w.released == kSquare && w.pressed == 0);
}

// The race must not change: the words are not in the pad record or the state.
void theRacesRecordIsTheSame() { static_assert(sizeof(Pad) == 56, "a menu word in the pad record would change the state's layout and hash"); }

}  // namespace

int main() {
  aPressAndARelease();
  theDecisionAndTheCancelAreMaskedEdges();
  theRepeatStartsAfterFortySixUpdatesAndThenEverySix();
  anIdlePadCountsAndRepeatsNothing();
  theWordsFollowTheRecord();
  theRacesRecordIsTheSame();
  if (g_failures == 0) std::printf("pad_menu_words_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
