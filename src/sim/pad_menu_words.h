#pragma once
// The pad record's words that only the menus read (register D67, the part K8 U0c took over): what the original's 0x20FA88 writes into a ready pad's record besides the ones the race uses.
// The race's record (`Pad`, pad_record.h) keeps the buttons of this tick and of the last (+0x1C, +0x1E) and the buttons that went down (+0x20); the words here are the rest of the same function's
// output: the buttons that were let go (+0x22), the pressed-or-repeat word (+0x24), the unchanged counter (+0x26), the decision word (+0x44), the cancel word (+0x46) and the two words that copy them
// (+0x48, +0x4A). No port in `sim` reads one (the race reads +0x1C and +0x20 only; the readers are the menus, the original's pause menu and results among them, which K8 ports in `ui`), so they are not
// part of `SimState`: they are a record of their own, which the program's menus keep (the host owns it, one for each pad) and no hash of the race covers.
//
// The original, at 0x20FA88, after the buttons were shifted and stored (`presentPad`):
//   released   = last & (held ^ last)                 +0x22
//   pressed    = held & ~last                         +0x20 and +0x24
//   when held == last the unchanged counter (+0x26) goes up by one; past 45 the repeat word is the held word and the counter goes back to 40
//   (so the first repeat comes after 46 unchanged updates, then every 6); when they differ the counter is 0
//   decision   = pressed & 0x840                      +0x44
//   cancel     = pressed & 0x10, or & 0x80 when the controller's type is 3      +0x46 and +0x4A
//   confirmB   = pressed & 0x40                       +0x48
// Not ported, as D67 says: the head for the pad mode 5 (+0x10 == 5: the buttons made from the analog bytes, the counter at +0x18), which the host never presents (`kPresentedMode` is 4), and the
// wheel's bookkeeping (+0x65 to +0x67, +0x6E, +0x76 to +0x7E, +0x84 to +0x88), which nothing reads.
#include <cstdint>

#include "sim/pad_record.h"

namespace kamata::sim {

// The thresholds of the repeat: 0x20FA88 compares the counter with 0x2D (45) and sets it to 0x28 (40) when it repeats.
inline constexpr std::uint16_t kPadRepeatAfter = 0x2D, kPadRepeatRestart = 0x28;
// The bits the words are masked with.
inline constexpr std::uint16_t kPadDecisionMask = 0x840, kPadCancelMask = 0x10, kPadCancelMaskWheel = 0x80, kPadConfirmBMask = 0x40;
// The controller type for which the cancel is the other button (the original's +0x14 == 3).
inline constexpr std::uint32_t kPadCancelWheelType = 3;

// The words, in the order of the record. All 16 bits, as the original's.
struct PadMenuWords {
  std::uint16_t pressed = 0;     // +0x20: held and not last tick's
  std::uint16_t released = 0;    // +0x22: last tick's and not held
  std::uint16_t repeat = 0;      // +0x24: the pressed edge, or the held word again once the counter passes 45
  std::uint16_t counter = 0;     // +0x26: the updates the buttons have not changed for (restarts at 40 on a repeat)
  std::uint16_t decision = 0;    // +0x44: pressed masked with 0x840
  std::uint16_t cancel = 0;      // +0x46: pressed masked with 0x10 (0x80 for type 3)
  std::uint16_t decisionB = 0;   // +0x48: pressed masked with 0x40
  std::uint16_t cancelB = 0;     // +0x4A: a copy of the cancel word
};

constexpr bool operator==(const PadMenuWords& a, const PadMenuWords& b) {
  return a.pressed == b.pressed && a.released == b.released && a.repeat == b.repeat && a.counter == b.counter && a.decision == b.decision && a.cancel == b.cancel &&
         a.decisionB == b.decisionB && a.cancelB == b.cancelB;
}

// 0x20EDA8 for a player with no controller: the whole record is cleared.
inline void clearPadMenuWords(PadMenuWords& words) { words = PadMenuWords{}; }

// 0x20FA88's words, from the buttons of this tick (`held`, the original's +0x1C), of the last tick (`last`, +0x1E) and the controller's type (+0x14). `words.counter` is the only word the function
// reads from its last tick.
inline void stepPadMenuWords(PadMenuWords& words, std::uint16_t held, std::uint16_t last, std::uint32_t type) {
  words.released = static_cast<std::uint16_t>(last & (held ^ last));
  words.pressed = static_cast<std::uint16_t>(held & ~last);
  words.repeat = words.pressed;
  if (held == last) {
    words.counter = static_cast<std::uint16_t>(words.counter + 1);
    if (words.counter > kPadRepeatAfter) {
      words.repeat = held;
      words.counter = kPadRepeatRestart;
    }
  } else {
    words.counter = 0;
  }
  words.cancel = static_cast<std::uint16_t>(words.pressed & (type == kPadCancelWheelType ? kPadCancelMaskWheel : kPadCancelMask));
  words.cancelB = words.cancel;
  words.decision = static_cast<std::uint16_t>(words.pressed & kPadDecisionMask);
  words.decisionB = static_cast<std::uint16_t>(words.pressed & kPadConfirmBMask);
}

// The same over the record the race's pad driver made (`presentPad`, which has shifted the buttons): the words of a pad that is plugged in. A pad that is not (`clearPad`) has them cleared by
// `clearPadMenuWords`.
inline void stepPadMenuWords(PadMenuWords& words, const Pad& pad) { stepPadMenuWords(words, pad.buttons, pad.lastButtons, pad.scheme); }

}  // namespace kamata::sim
