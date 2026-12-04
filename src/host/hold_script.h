#pragma once
// The developer's way to hold a run that no one is playing (ours, `--settings-hold T:N`, plan S1): at tick T the run is held for N pictures and then released. It is what the gate of S1 uses to show that a hold
// changes neither the replay hash nor the audio hash, and to look at the hold by hand. Pure: no window, no clock.
//
// The tick is the one `--press` counts: the flow's tick (every mode, from the program's first tick) in the flow, and the race's own tick in `--race`.
//
// The script is not part of the loop: the run advances it from the window's event pump (`LoopHost::pump`), before the loop reads the hold, and it touches only the developer's reason of the `RunHold`, so that it
// never lets go of a hold the settings menu has on. Loop thread only (run_hold.h).
#include <cstdint>

#include "host/run_hold.h"

namespace kamata::host {

struct HoldPlan {
  std::uint64_t tick = 0;       // the hold starts at the first picture after this many ticks have run
  std::uint64_t pictures = 0;   // and lasts this many pictures
};

class HoldScript {
 public:
  // `hold` is the run's switch: it outlives the script.
  HoldScript(RunHold& hold, HoldPlan plan) : hold_(hold), plan_(plan) {}

  // Called once for each picture, before the picture's ticks are decided, with the ticks the run has had. Holds when the plan's tick is reached and releases once the plan's pictures have been held.
  void advance(std::uint64_t ticks) {
    if (state_ == State::Waiting && ticks >= plan_.tick) {
      hold_.hold(RunHold::Reason::Developer);
      state_ = State::Holding;
    }
    if (state_ != State::Holding) return;
    if (heldPictures_ == plan_.pictures) {
      hold_.release(RunHold::Reason::Developer);
      state_ = State::Done;
    } else {
      ++heldPictures_;
    }
  }

 private:
  enum class State : std::uint8_t { Waiting, Holding, Done };
  RunHold& hold_;
  HoldPlan plan_;
  State state_ = State::Waiting;
  std::uint64_t heldPictures_ = 0;
};

}  // namespace kamata::host
