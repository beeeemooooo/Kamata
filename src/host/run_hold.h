#pragma once
// Ours (docs/SETTINGS_PLAN.md 2.2, piece S1): the hold of a windowed run. While it is on, the game is paused for the player: the race loop steps no tick of any screen or race and passes no input to them, the
// host's sound is stopped and the controller quiet, and the pictures go on at the display's pace, each the last one's scene again (same tick, same interpolation), so that an overlay can be drawn over it. It is not
// the focus suspend (`LoopHost::suspended`), which draws nothing.
//
// The hold is invisible to the simulation: no tick runs while it is on, so a race's recording, its replay hash and its audio hash are those of a run with no hold (plan R-4, the gate of S1). On release the
// pacer is re-based as it is after a pause (`FramePacer::resume`), so no tick is caught up.
//
// The switch is a small object the run owns and lends to its holders (the settings overlay, the developer's `HoldScript`) and to the loop, which reads it; it is not a global. Each holder has a reason of its own, so
// that one releasing its hold does not let go of another's (the developer's script ending while the menu is open): the run is held while any reason holds.
//
// Thread contract: the loop's thread only. The holders are called from the host's event pump (`LoopHost::pump`) and the loop reads `held()` once a picture, all on that thread; nothing here is atomic.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::host {

class RunHold {
 public:
  enum class Reason : std::uint8_t { Developer, Menu };

  void hold(Reason reason) { held_[index(reason)] = true; }
  void release(Reason reason) { held_[index(reason)] = false; }
  bool held(Reason reason) const { return held_[index(reason)]; }
  bool held() const { return held_[0] || held_[1]; }

 private:
  static constexpr std::size_t index(Reason reason) { return static_cast<std::size_t>(reason); }
  std::array<bool, 2> held_{};
};

}  // namespace kamata::host
