#pragma once
// The title's state machine: the game's handler `0x24EBB8` (docs/behaviour/title-screen.md 2), one call a tick, with the words it keeps (`0x1E30804` state, `0x1E30828` sub-mode, `0x1E3081C` counter, gp - 0x6958 the build's started word and the library's toggle word at gp - 0x695C) and the calls it makes put
// behind `TitleServices`: the sound bank's load (`0x29A018`) and the leaving fade (`0x259E30`). States 2 and 3 (the attract script, the demo's load) are the screens that follow: the machine only enters them. The machine does not draw and does not know what the services do; it asks them in the game's order, and a fuzzed
// test (tests/v0/v0_title.cpp) runs it against the generated `0x24EBB8` with the same answers.
#include <cstdint>
#include <vector>

#include "view/title_frame.h"

namespace kamata::ui {

// What the handler asks of the rest of the program, in the order it asks. Each call is made exactly where the game's code makes it (a call with side effects, like the fade's step, is made at most
// once a tick per place).
class TitleServices {
 public:
  virtual ~TitleServices() = default;
  virtual bool bankReady() = 0;        // 0x29A018 == 1: the title's sound bank is loaded (state 0, every tick until it says so)
  virtual bool fadeDone() = 0;         // 0x259E30 == 1: the leaving fade has reached its last step (it takes a step on every call)
};

enum class TitleState : std::uint8_t { Build = 0, Run = 1, Attract = 2, DemoLoad = 3 };
enum class TitleSubMode : std::uint8_t { Idle = 0, Waiting = 1, StartFade = 2, TimeOutFade = 3 };

inline constexpr std::uint32_t kTitleTimeOut = 899;    // the counter above which a waiting title times out (`899 < counter`)
inline constexpr std::uint32_t kTitleCounterCue = 200;

// What one call did, besides the words it changed.
struct TitleStepResult {
  view::TitleExit exit = view::TitleExit::None;
  bool pictureDrawn = false;                      // the state-1 branch ran its picture function (`0x24A030(counter)`) at its end
  std::vector<view::TitleSound> sounds;
};

class TitleMachine {
 public:
  // `attractNext` is the toggle word's value when the title is entered: false (0) the first time the program runs: the first time-out goes to the demo, the next to the attract script, and so on.
  explicit TitleMachine(bool attractNext = false) : attractNext_(attractNext) {}

  TitleStepResult step(bool start, TitleServices& services);

  TitleState state() const { return state_; }
  TitleSubMode subMode() const { return subMode_; }
  std::uint32_t counter() const { return counter_; }
  bool building() const { return building_; }
  bool attractNext() const { return attractNext_; }   // the toggle word: the next time-out goes to the attract script when true, to the demo when false

  // The words of a title that starts over (a new entry into the mode): state 0, counter and sub-mode 0, the toggle kept.
  void restart();

 private:
  TitleState state_ = TitleState::Build;
  TitleSubMode subMode_ = TitleSubMode::Idle;
  std::uint32_t counter_ = 0;
  bool building_ = false;     // `iGpffff96a8`: the build has started (its first call has been made)
  bool attractNext_ = false;   // `gp - 0x695C`
};

}  // namespace kamata::ui
