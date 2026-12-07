#pragma once
// What runs before the race's first tick (register D489): the screens of the mode machine (src/flow), stepped once a tick over the player's Start, and the hand-over of the library's
// random state to the race. The race loop (race_loop.h) asks this class three things and knows nothing else of the screens: whether the next tick is a screen's, to step it, and
// to hand the race its start (the demo is a screen of the machine, with the race's picture: `RacePicture`). Start is the host's control, or pressed by itself from a screen tick (`startAtTick`) for a run that no one plays. While a screen that draws is in front, `picture` is its picture.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/status.h"
#include <span>
#include "flow/flow.h"
#include "host/control_script.h"
#include "host/control_state.h"
#include "host/menu_pad_driver.h"
#include "host/race_controls.h"
#include "host/race_failure.h"
#include "host/race_picture.h"
#include "host/screen_picture.h"
#include "host/race_session.h"

namespace kamata::host {

// The pictures of the screens the machine runs, by mode (the index is `flow::Mode`'s value); a mode with none draws nothing. They outlive the lead-in. (An array and not a field a mode: a screen with a picture is
// given its slot, and the lead-in has no switch to extend, D541.)
using LeadPictures = std::array<const ScreenPictureSource*, flow::kModeCount>;

// The races the machine shows, by mode: the demo's. A mode has a screen's picture or a race's, not both.
using LeadRaces = std::array<const RacePictureSource*, flow::kModeCount>;

// The modes whose screen renders its own sound block each tick (the game's menus, and the logo and the title when given a `ScreenSound`, the demo's race, the game's results, the Replay: `FlowLead::soundsOf`): the
// screens' music (`FlowMusic`) must not write one as well in their ticks.
using LeadSounds = std::array<bool, flow::kModeCount>;

class LeadIn final : public RaceControls {
 public:
  // `script` (ours, `--press`) is the controls of a run that has none of its own: it outlives the lead-in. `failure`, when given, is where a race screen says it failed (`failed`): it outlives the lead-in.
  LeadIn(flow::Flow& flow, std::optional<std::uint64_t> startAtTick, const LeadPictures& pictures = {}, const LeadRaces& races = {}, std::span<const ScriptedPress> script = {},
         const RaceFailure* failure = nullptr, const LeadSounds& sounds = {})
      : flow_(flow), startAtTick_(startAtTick), pictures_(pictures), races_(races), script_(script), failure_(failure), sounds_(sounds) {}

  // True while a screen is in front: the next tick is a screen's, not the race's.
  bool stepping() const { return !flow_.hostRunsRace(); }
  // True until the race has had its first tick: the pictures are of nothing (a screen's, or the race's before it has facts to draw).
  bool blank(std::uint64_t raceTicks) const { return stepping() || raceTicks == 0; }
  std::uint64_t ticks() const { return flow_.ticks(); }   // the screens' ticks so far
  // The race as a screen of the machine (race-flow-host.md 2): whether it is in front, and the ticks it has had so far over all its entries.
  flow::Mode mode() const { return flow_.mode(); }   // the mode in front
  bool raceInFront() const { return flow_.mode() == flow::Mode::Race && !flow_.hostRunsRace(); }
  // The screen in front renders its own sound block each tick (`LeadSounds`: the menus, K8 A1; the logo and the title when given a `ScreenSound`, playtest 1.3; the demo's race, K8 A2; the game's results and the Replay, docs/status/k8/playtest-2.md 2), so the screens' music (`FlowMusic`) must not write one as well.
  bool screenRendersSound() const { return rendersSound(flow_.mode()); }
  bool rendersSound(flow::Mode mode) const { return sounds_[static_cast<std::size_t>(mode)]; }   // the same of any mode, in front or not
  std::uint64_t raceTicks() const { return raceTicks_; }
  // A race of the flow failed (a refused tick, a race that cannot start or be restarted): the run ends, and `failure` says why.
  bool failed() const { return failure_ != nullptr && failure_->any(); }
  const std::string& failure() const { return failure_->message(); }

  // The picture of the screen in front: its last tick (before its first tick, a frame that draws nothing); none in the race and for a mode whose screen was given no picture.
  std::optional<ScreenPicture> picture() const {
    const ScreenPictureSource* source = pictures_[static_cast<std::size_t>(flow_.mode())];
    return source != nullptr ? std::optional<ScreenPicture>(source->picture()) : std::nullopt;
  }

  // The race in front, as the facts of its last two ticks: the demo's (before its first tick they have no camera); none for any other mode.
  std::optional<RacePicture> race() const {
    const RacePictureSource* source = races_[static_cast<std::size_t>(flow_.mode())];
    return source != nullptr ? std::optional<RacePicture>(source->race()) : std::nullopt;
  }

  // One tick of the screen in front. `given` is empty in a run that must be reproducible (its inputs are not recorded): then the run is played by its script (`--press`, ours) if it has one, else only the scripted Start is
  // pressed. The scripted Start is a press and a release: it is held while the mode it began in is in front, let go for the one tick after the mode changes, and pressed again (flow.md 2.5), so that a press that ended the demo
  // does not mask the later one. A scripted Start is also the Start of the controls the screens that read them (the menus, the results) are given, in every mode but the race, whose pads stay idle unless the run has a script of presses.
  void step(const std::optional<ControlState>& given) {
    if (raceInFront()) ++raceTicks_;
    bool scripted = false;
    if (startAtTick_.has_value() && flow_.ticks() >= *startAtTick_) {
      if (pressedIn_.has_value() && *pressedIn_ != flow_.mode()) {
        pressedIn_.reset();   // released for this tick
      } else {
        pressedIn_ = flow_.mode();
        scripted = true;
      }
    }
    std::optional<ControlState> controls = given;
    if (!controls.has_value() && (!script_.empty() || startAtTick_.has_value())) {
      controls = scriptedControls(script_, flow_.ticks());
      if (!raceInFront()) controls->start = controls->start || scripted;   // the scripted Start walks the screens in every mode but the race, where it would pause it
      else if (script_.empty()) controls.reset();                          // a race of a run scripted by its Start only: idle pads
    }
    controls_ = controls;
    flow::ScreenInput input;
    input.start = (controls.has_value() && controls->start) || scripted;
    if (controls.has_value()) {   // the shoulder buttons are the player's alone: a run with no controls has none
      input.l1 = controls->l1;
      input.r1 = controls->r1;
    }
    // The game's menus read the pad's words (K8 H0): the pad driver runs over the controls of the tick while they, the game's results (K8 H4, the same words) or the music player (its row is the menus') are in front.
    if (flow_.mode() == flow::Mode::Menus || flow_.mode() == flow::Mode::Results || flow_.mode() == flow::Mode::MusicPlayer) input.pads = menuPads_.step(controls);
    flow_.step(input);
  }

  // The controls of the tick being stepped, for a screen that reads more than Start (the race, the menus); none in a run that must be reproducible.
  const std::optional<ControlState>& controls() const override { return controls_; }
  // Whether the Escape key ends the run in the screen in front: in every mode but a race and the results, which use it themselves, and the wait for the player's race (register D1051).
  bool escapeQuits() const {
    if (flow_.hostRunsRace()) return true;   // the host's loop runs the race: nothing of the race's is on Escape
    if (flow_.mode() == flow::Mode::Loading && flow::waitsForPlayersRace(flow_.entered())) return false;   // the wait for a race the player chose (the menus' or a retire): three seconds, not a way out
    const flow::Mode mode = flow_.mode();
    // The Replay uses Escape as the race does: it ends the replay. The menus read it as their cancel (the pad's Triangle, `ControlState::back`), and so does the ending (K8 H0, u0c2.md 3.6).
    return mode != flow::Mode::Race && mode != flow::Mode::Results && mode != flow::Mode::Replay && mode != flow::Mode::Menus && mode != flow::Mode::Ending &&
           mode != flow::Mode::MusicPlayer;   // (the music player's pads are the menus')
  }

  // At the race's first tick: the library's random state the screens left becomes the race's (but for a race whose sound loader sets it: `RaceSession::handOverLibraryRandom`).
  core::Status handOver(RaceSession& race) const { return race.handOverLibraryRandom(flow_.libraryRandom()); }

 private:
  flow::Flow& flow_;
  std::optional<std::uint64_t> startAtTick_;
  LeadPictures pictures_;
  LeadRaces races_;
  std::span<const ScriptedPress> script_;
  const RaceFailure* failure_;
  LeadSounds sounds_;
  std::uint64_t raceTicks_ = 0;
  MenuPadDriver menuPads_;                 // the menus' pad records: one for each port for the life of the program (the unchanged counter is state)
  std::optional<ControlState> controls_;   // the last tick's
  std::optional<flow::Mode> pressedIn_;   // the mode the scripted Start was pressed in, while it is held
};

}  // namespace kamata::host
