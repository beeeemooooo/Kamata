#include "flow/flow.h"

#include <cassert>

namespace kamata::flow {

namespace {

// The mode that follows `mode` when its screen ended as `exit` (docs/behaviour/flow.md 2.2, 5.2 and 6). A run with the game's menus (`Screens::menus`, K8) sends the title's Menus exit to them and the race's exits back
// to them (section 6); a run that has none is the machine as it was before them: the title's Menus leads to the race, the game's default one. The title's Demo leads to the demo; its Attract, the cinematic, leads to the cinematic when the run has the screen (D870; the owner's goal of 2026-11-12 supersedes decision S) and to the demo otherwise (accepted debt, D540). The demo, however it ended, leads to a new title.
// A run with no demo screen sends the title's Demo to the race and its Attract to a new title, as it did before the demo was a mode. A run with the loading screen puts it between the title's Demo or Attract and the demo (the game loads
// a demo's race for its Demo turn only, but Kamata shows the next demo on the cinematic's turn as well, so the wait and the load stand there too: ours, loading-screen.md 1.4, demo-selector.md 6); the wait's Start leads back to a new title, and its end to the demo.
Mode after(Mode mode, ScreenExit exit, ScreenExit entered, const Screens& screens) {
  switch (mode) {
    case Mode::Logo: return screens.cinematic != nullptr ? Mode::Cinematic : Mode::Title;
    case Mode::Cinematic: return Mode::Title;   // the End step and the Start skip lead to the title in the same tick (cinematic.md 2.3)
    case Mode::Title:
      if (exit == ScreenExit::Menus && screens.menus != nullptr) return Mode::Menus;   // K8: the game's menus take the title's Start; the race's direct start is for a run that has none
      if (exit == ScreenExit::Menus) return Mode::Race;
      if (exit == ScreenExit::Attract && screens.cinematic != nullptr) return screens.loading != nullptr ? Mode::Loading : Mode::Cinematic;   // the loop: title, demo, title, (wait,) cinematic, title, demo (title-screen.md 2.4)
      if (screens.demo != nullptr) return screens.loading != nullptr ? Mode::Loading : Mode::Demo;
      return exit == ScreenExit::Attract ? Mode::Title : Mode::Race;
    case Mode::Loading:
      if (exit == ScreenExit::Back) return screens.menus != nullptr && entered == ScreenExit::RaceChosen ? Mode::Menus : Mode::Title;   // a menus race's wait that failed (`Back`): the menus again
      if (waitsForPlayersRace(entered)) return Mode::Race;   // the wait for the player's race (the menus' choice, the pause menu's retire)
      return exit == ScreenExit::Attract && screens.cinematic != nullptr ? Mode::Cinematic : Mode::Demo;   // the wait for the cinematic (the title's Attract turn) ends in it
    case Mode::Demo: return Mode::Title;
    case Mode::Results:
      if (exit == ScreenExit::Replay && screens.replay != nullptr) return Mode::Replay;   // REPLAY: the race again from its tape
      if (exit == ScreenExit::Restart && screens.loading != nullptr) return Mode::Loading;   // the game's RETRY (K8 H4, 0x212DA8's answer 2): the same race as a fresh load, which the wait holds
      return Mode::Menus;   // any other way on: the results' "menus" choice (a run with results has the menus: `checkScreens`)
    case Mode::Replay: return Mode::Results;   // however it ended (the fade's end, Start): the game is back at the results (0x216620's end, 0x20002)
    case Mode::Race:
      if (screens.race == nullptr) return Mode::Race;
      // A round of the Grand Prix that a host hands to the menus' runner itself (no screen sends it today: the game's results, K8 H4, take a round's end as `Finished`).
      if (exit == ScreenExit::RoundFinished) return Mode::Menus;
      // A race that ran to its end: the game's results when the run has them (K8 H4), else the menus.
      if (exit == ScreenExit::Finished) return screens.results != nullptr ? Mode::Results : Mode::Menus;
      if (exit == ScreenExit::Restart) return Mode::Loading;   // a restart is a fresh load, which the wait holds (`checkScreens` refuses a race screen without it)
      return Mode::Menus;   // Left (the pause menu's quit), and any other way out of the race: the menus (a race screen has them: `checkScreens`)
    case Mode::Menus:
      if (exit == ScreenExit::Back) return Mode::Title;
      if (exit == ScreenExit::Ending) return screens.ending != nullptr ? Mode::Ending : Mode::Menus;   // a run with no ending skips it: the menus again
      if (exit == ScreenExit::RaceChosen) return screens.loading != nullptr ? Mode::Loading : Mode::Race;   // the typed race choice: the wait for its load, (`entered` says RaceChosen)
      if (exit == ScreenExit::MusicPlayer) return screens.musicPlayer != nullptr ? Mode::MusicPlayer : Mode::Menus;   // the options' music player (its preview is loaded behind the menus' own poll)
      return Mode::Menus;   // any other exit names nothing: the menus go on
    case Mode::Ending: return Mode::Menus;   // however it ended: the handler 0x237ED8 writes 0x50001, the menus' tick
    case Mode::MusicPlayer: return Mode::Menus;   // the preview's fade ended: the demo wrapper writes the menus' 0x50001 (`0x1DDF590`)
  }
  return Mode::Race;
}

// What the next screen is told of how the one before it ended (`ScreenContext::entered`): a run without the cinematic shows the next demo on the attract turn, so the wait there is the demo's.
ScreenExit enteredFrom(Mode mode, ScreenExit exit, const Screens& screens) {
  if (mode == Mode::Ending) return ScreenExit::Ending;   // the menus are told they come back from the ending
  if (mode == Mode::MusicPlayer) return ScreenExit::MusicPlayer;   // and from the music player
  return exit == ScreenExit::Attract && screens.cinematic == nullptr ? ScreenExit::Demo : exit; }

}  // namespace

core::Status checkScreens(const Screens& screens) {
  if (screens.race != nullptr && screens.loading == nullptr) return core::failed("flow: the race is a screen but there is no loading screen: a retire is a fresh load, which the wait holds");
  if ((screens.race != nullptr || screens.results != nullptr || screens.replay != nullptr) && screens.menus == nullptr) return core::failed("flow: there is a race, results or replay screen but no menus: a race is chosen in the menus and leads back to them");
  if (screens.ending != nullptr && screens.menus == nullptr) return core::failed("flow: there is an ending screen but no menus: the ending leads back to the menus");
  if (screens.musicPlayer != nullptr && screens.menus == nullptr) return core::failed("flow: there is a music player screen but no menus: the player is entered from the options and leads back to them");
  return core::done();
}

core::Outcome<std::unique_ptr<Flow>> Flow::make(const Screens& screens, std::uint32_t libraryRandom) {
  using Result = core::Outcome<std::unique_ptr<Flow>>;
  if (const core::Status checked = checkScreens(screens); !checked.ok()) return Result::failure(checked.error);
  return Result::success(std::make_unique<Flow>(screens, libraryRandom));
}

Flow::Flow(const Screens& screens, std::uint32_t libraryRandom) : screens_(screens), random_{libraryRandom} { assert(checkScreens(screens).ok()); }

void Flow::step(const ScreenInput& input) {
  Screen* screen = nullptr;
  switch (mode_) {
    case Mode::Logo: screen = &screens_.logo; break;
    case Mode::Cinematic: screen = screens_.cinematic; break;
    case Mode::Title: screen = &screens_.title; break;
    case Mode::Loading: screen = screens_.loading; break;
    case Mode::Demo: screen = screens_.demo; break;
    case Mode::Results: screen = screens_.results; break;
    case Mode::Replay: screen = screens_.replay; break;
    case Mode::Menus: screen = screens_.menus; break;
    case Mode::Ending: screen = screens_.ending; break;
    case Mode::MusicPlayer: screen = screens_.musicPlayer; break;
    case Mode::Race:
      if (screens_.race == nullptr) return;   // the host's loop runs the race
      screen = screens_.race;
      break;
  }
  ScreenInput seen = input;
  seen.start = startMask_.apply(input.start);
  ScreenContext context{random_, entered_, ticks_, &shake_};
  const ScreenStatus status = screen->step(seen, context);
  ++ticks_;
  ++ticksInMode_;
  if (status == ScreenStatus::Done) {
    const ScreenExit exit = screen->exit();
    if (mode_ == Mode::Demo && exit == ScreenExit::Menus && input.start) startMask_.arm();   // the player's press ended the demo
    const Mode ended = mode_;
    mode_ = after(ended, exit, entered_, screens_);
    entered_ = enteredFrom(ended, exit, screens_);
    ticksInMode_ = 0;
  }
}

}  // namespace kamata::flow
