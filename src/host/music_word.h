#pragma once
// The game's one music word, 0x1DC0040 (the sound library's entry of the chosen track less 6; -1 none), which has one owner in the host. The game keeps it in one place: the course card, the pause's sound page and the
// options write it (`0x24EB88` the card, `0x25F50C` the pause's sound page, `0x2663C8` the options: a stream id less 6), and the demo's selector writes it too (`0x218F98`, in `0x218E68`: it stores `0x1DC0040` from the
// table at `0x2F28D0`); nothing else resets it. The race's set-up `0x213D58` copies it to the race's track word `0x1DC0B74` (`Race::trackChoice`; the copy is `0x214474`) at every start, a Retry's too: the Retry is the race
// handler's set-up `0x212098` again (its one caller of `0x213D58`, the call at `0x2120D0`), with nothing between that writes the word. The pause's resume copies it too (`0x21294C`). The runners of the modes other than the Grand Prix
// give the word 0 (D1947), which is the start of every race of those modes. So:
//  - a race chosen elsewhere (the menus' card, the default race) puts its track here when it is loaded (`PlayerStage::load`);
//  - the pause opens on the word and writes it back when its sound page changes it (`GamePause`);
//  - a Retry (`PlayerStage::reload`) starts the race over from the word, not from the track its first start had (and fails for a word that is no track of the game).
// The word is the composition root's (`RunRaces`, a test's local): `PlayerStage` and `GamePause` each take it by reference, so no abstraction in between can split it in two.
// The Grand Prix's next round goes through the course card, which writes the word again from the music table (`select_course.cpp`), so a track picked on a pause's sound page lasts to the end of that race and its Retries,
// and not past the next card.
#include <cstdint>

namespace kamata::host {

class MusicWord {
 public:
  std::int32_t get() const { return value_; }
  void set(std::int32_t track) { value_ = track; }

 private:
  std::int32_t value_ = -1;
};

}  // namespace kamata::host
