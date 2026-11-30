#pragma once
// What the player's race screen needs of the pause (K8 H3): the game's pause menu (`GamePause`) behind an interface, so that the race screen holds a pause that is always there. The menus (and so the pause) come late
// in a run (fast boot C): the flow makes the race screen with a forwarder (`LatePause`, flow_lead.h) that the menus' arrival attaches the game's pause to.
//
// The race tells the pause the tick's controls every tick (`feedPads`: the game's pad driver runs before the handler whether or not the race is paused, so the repeat counter is right when a pause opens), when a pause
// opens (`open`) and each paused tick (`step`), and maps the answer to the simulation's pause choice itself: this header includes nothing of the simulation (the layering check).
#include <cstdint>
#include <optional>
#include <vector>

#include "core/contract.h"
#include "host/control_state.h"
#include "host/screen_picture.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::host {

class RacePause {
 public:
  // What the race tells the pause at a paused tick: the race mode's word (`0x1DBFCE0`: 0 Grand Prix ... 6 two players) and the pad port that paused (`0x1DC015C`).
  struct Facts {
    std::uint32_t raceMode = 0;
    std::uint32_t port = 0;
    ui::menu::RaceFacts race{};   // the words the retire page (state 3) reads: the laps, the lap times (the race screen names them from the simulation's record)
  };
  enum class Kind : std::uint8_t {
    Stay,        // the pause is up
    Exit,        // the pause ended: `code` is the game's (0 resume, 2 retire, 4 quit)
    Unported,    // the pause reached a state no one has ported (the RETRY / QUIT GP page): the race's screen takes the retire for it
    SoundPage,   // the pause is up on its sound page (the menu's result 16): the race answers it (the simulation stops the music on the first such tick, `sim::stepPauseMusic`)
  };
  struct Answer {
    Kind kind = Kind::Stay;
    std::uint32_t code = 0;
    // For an Exit with code 0 (a resume): the menu's music word (0x1DC0040: -1 none, 0 to 13), which the simulation copies into the race's track when the sound page was shown.
    std::int32_t musicChoice = -1;
  };

  virtual ~RacePause() = default;

  // A race begins: the pause's words are as a game's start leaves them.
  virtual void reset() = 0;
  // The tick's controls (none: a pad with nothing pressed), every tick of the race. `paused`: Escape is the pad's Triangle while the menu is up.
  virtual void feedPads(const std::optional<ControlState>& controls, bool paused) = 0;
  // A pause begins.
  virtual void open() = 0;
  // One tick of the pause over the pad words `feedPads` made.
  virtual Answer step(const Facts& facts) = 0;
  // The last step's picture, over the race; null before the first step of a pause.
  virtual const MenuScenePicture* picture() const = 0;

  // K8 F1 (D1886): the pause's sound. A race begins (`startSound`) and ends (`stopSound`); every race tick, paused or not, is bracketed by `beginSoundTick` (before `step`) and `endSoundTick` (after it, before the race's own
  // tick, whose sound adds the lane). `soundLane` is null when the pause has no sound.
  virtual std::vector<std::int16_t>* soundLane() = 0;
  virtual void startSound() = 0;
  virtual void stopSound() = 0;
  virtual void beginSoundTick() = 0;
  virtual void endSoundTick() = 0;
};

// The pause of a race that is driven to a point it does not pause at (the shot tools that run a race to a tick, the tests of a race alone): it does nothing every tick, and a pause that opens is a contract violation.
class NeverPause final : public RacePause {
 public:
  void reset() override {}
  void feedPads(const std::optional<ControlState>&, bool) override {}
  void open() override { core::contractViolation("a race given no pause paused"); }
  Answer step(const Facts&) override { core::contractViolation("a race given no pause paused"); }
  const MenuScenePicture* picture() const override { return nullptr; }
  std::vector<std::int16_t>* soundLane() override { return nullptr; }
  void startSound() override {}
  void stopSound() override {}
  void beginSoundTick() override {}
  void endSoundTick() override {}
};

}  // namespace kamata::host
