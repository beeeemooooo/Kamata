#pragma once
// The game's own results after a race (K8 H4, docs/status/k8/h4.md 2.2): the flow's `Mode::Results` in a `--menus` run, the host's `0x212DA8`. Each tick it steps the results dispatcher R0 (`0x274018`, ported by U2b) over
// the menus' own state, record, services and sound (`MenuFlowScreen::stepRaceSide`), since the results read and write the menu block and the record's Grand Prix words and hand the menus back to the runner's next state.
//
// Entry: from the race (`entered` Finished) the race's words are read once (`RaceSession::resultsFacts`, the course from the menus' choice); a race that finished, whose replay is offered, first goes to the analysis
// replay (the game's 0x20003 and 0x20004: the screen ends at once with `Replay`, drawing nothing) and comes back here. Every entry does `0x250440` (`beginRaceSide`).
// Answers (`0x212DA8`): 1 stay; 2 RETRY: the same race as a fresh load (`PlayerRaces::reload`), `Restart`; 3 REPLAY: `Replay`; 4 and 5: `Next`, the menus, where the runner's states 0x11 and -3 go on. R2's REPLAY of a
// finished race is `Unported` (its fade is not ported): taken as REPLAY. Any other `Unported` is said once and ends as `Finished`: the menus then start again at the main menu (D1425's fallback).
// The picture is a screen of its own on black (the results replace the race: `0x212DA8` updates and draws no race), through the race-side `MenuLayers` (the pause's: the race helpers' art).
#include <cstdint>
#include <optional>
#include <set>

#include "flow/screen.h"
#include "host/player_races.h"
#include "host/race_failure.h"
#include "host/screen_picture.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::host {

class MenuFlowScreen;
class MenuLayers;

class GameResults final : public flow::Screen, public ScreenPictureSource {
 public:
  struct Parts {
    MenuFlowScreen& menus;
    PlayerRaces& races;
    MenuLayers& layers;      // the race-side conversion (the pause's; never at the same time as the pause)
    RaceFailure& failure;
    bool hasReplay = false;  // the flow has the Replay screen
    bool quiet = false;
  };
  explicit GameResults(Parts parts);

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return exit_; }
  // The last tick's results; before the first, a frame that draws nothing (black).
  ScreenPicture picture() const override { return &picture_; }

  const ui::menu::RaceFacts& facts() const { return facts_; }
  std::uint32_t raceMode() const { return raceMode_; }
  std::uint64_t ticks() const { return ticks_; }

 private:
  void takeFacts();
  flow::ScreenStatus finish(flow::ScreenExit exit);
  void note(const std::string& line);

  Parts parts_;
  std::size_t row_ = 0;
  ui::menu::RaceFacts facts_{};
  std::uint32_t raceMode_ = 0;
  bool analysisShown_ = false;     // this race's analysis replay has been played
  bool started_ = false;
  std::uint64_t lastTick_ = 0;
  std::uint64_t ticks_ = 0;
  MenuScenePicture picture_;
  flow::ScreenExit exit_ = flow::ScreenExit::Next;
  std::set<std::uint32_t> noted_;
};

}  // namespace kamata::host
