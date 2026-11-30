#include "host/player_race_flow_screen.h"

#include <cstdio>
#include <string>

#include "career/rules/distance.h"
// The simulation's two enums only, and here, not in the header, which includes the view: in src only the adapters include both (the layering check's src rule). The race's words come through `RaceSession`.
#include "host/record_sound_steps.h"
#include "sim/pause_choice.h"
#include "sim/race_outcome.h"

namespace kamata::host {

RacePicture PlayerRaceFlowScreen::race() const {
  RaceStage& stage = races_.stage();
  RacePicture picture{.previous = &stage.observed().previous(), .current = &stage.observed().current(), .frames = &stage.frames(), .scene = SceneId::Race};
  if (paused_) picture.gameOverlay = pause_.picture();
  return picture;
}

// The game's pause for this tick: the pause menu's code as the handler `0x212748` reads it (0 resume, 2 retire, 4 quit; the codes while it is up are none). The state the screen has not been ported to (the RETRY / QUIT GP page
// after the retire's fade) is the retire, the page's first choice, said once (register D1623).
static sim::PauseInput gamePauseChoice(RacePause& pause, const RaceSession& session, bool& unportedNoted_, RaceFailure& failure) {
  // The race words the retire page reads come from the session (`RaceSession::pauseFacts`, register D1630).
  const RaceSession::PauseFacts words = session.pauseFacts();
  ui::menu::RaceFacts facts;
  facts.lapCount = words.lapCount;
  facts.direction = words.direction;
  facts.lapRecordCount = words.lapRecordCount;
  facts.lapTimes = words.lapTimes;
  const RacePause::Answer answer = pause.step({.raceMode = words.raceMode, .port = words.port, .race = facts});
  switch (answer.kind) {
    case RacePause::Kind::Stay: return sim::PauseChoice::None;
    case RacePause::Kind::SoundPage: return sim::PauseChoice::SoundPage;
    case RacePause::Kind::Unported:
      if (!unportedNoted_) std::fprintf(stderr, "pause: the game's pause reached a part that is not ported (the RETRY / QUIT GP page of a mode other than the Grand Prix, modes 3 and 6 at state 2); the retire goes on as RETRY\n");
      unportedNoted_ = true;
      return sim::PauseChoice::Retire;
    case RacePause::Kind::Exit:
      if (answer.code == 0) {   // the resume carries the menu's music word (the simulation copies it when the sound page was shown); the word comes from the pause's data, so it is checked here
        if (!sim::isMusicWord(answer.musicChoice)) {
          failure.set("the pause's sound page left the music word " + std::to_string(answer.musicChoice) + ", which is no track of the game (-1 to 13)");
          return sim::PauseChoice::None;   // (the run ends with the failure: no resume is given)
        }
        return sim::resumeWithMusic(answer.musicChoice);
      }
      return answer.code == 2 ? sim::PauseChoice::Retire : sim::PauseChoice::Quit;
  }
  return sim::PauseChoice::None;
}

// The entry: Start is masked until it has been let go, the pause is closed and the race has the library's random state the screens before it left (a race with sound tables of its own keeps its own, `handOverLibraryRandom`).
bool PlayerRaceFlowScreen::enter(flow::ScreenContext& context) {
  entered_ = true;
  mask_.arm();
  paused_ = false;
  escapeHeld_ = false;
  pause_.reset();
  exit_ = flow::ScreenExit::Next;
  RaceStage& stage = races_.stage();
  if (pause_.soundLane() != nullptr && stage.mixSoundLane(pause_.soundLane())) pause_.startSound();   // K8 F1 (D1886): the pause's cues, added to the race's block
                                                                                                                                               // (only the ring hears them); a race with no sound has none
  if (stage.ticks() == 0) {
    if (context.shake != nullptr) stage.session().carryShake(*context.shake);
    const core::Status handed = stage.session().handOverLibraryRandom(context.random.state);
    if (!handed.ok()) {
      failure_.set("the race cannot start: " + handed.error);
      return false;
    }
  }
  return true;
}

flow::ScreenStatus PlayerRaceFlowScreen::leave(flow::ScreenExit exit) {
  exit_ = exit;
  // The race's end (`0x2144C0`): the career's odometer, once a race that has been left by the game's own rules (a refused tick or a race that cannot start is not an end the game has).
  constexpr std::uint32_t kTwoPlayers = 6;   // `0x2144C0` makes the call in every race mode but the two players' (race-flow.md 3 step 6)
  if (record_ != nullptr && races_.stage().session().outcome() != sim::RaceOutcome::Running && races_.stage().session().raceMode() != kTwoPlayers) {
    const RaceSession& session = races_.stage().session();
    if (const std::optional<std::int32_t> distance = session.playerDistance()) career::add_race_distance(*record_, *distance, session.raceMode());
  }
  paused_ = false;
  entered_ = false;
  races_.stage().mixSoundLane(nullptr);
  pause_.stopSound();
  races_.stage().close();
  races_.ended(exit);
  if (exit == flow::ScreenExit::Restart) {   // the pause menu's retire: a fresh load, never a reset in place
    if (record_ != nullptr) races_.useSoundSteps(soundStepsOf(*record_));   // (the pause's sound page may have changed the volumes: the new race plays with them)
    if (const core::Status reloaded = races_.reload(); !reloaded.ok()) {
      failure_.set("the race cannot be restarted: " + reloaded.error);
      exit_ = flow::ScreenExit::Left;
    }
  }
  return flow::ScreenStatus::Done;
}

flow::ScreenStatus PlayerRaceFlowScreen::step(const flow::ScreenInput&, flow::ScreenContext& context) {
  if (!entered_ && !enter(context)) return leave(flow::ScreenExit::Left);   // a race that cannot start ends as one left
  RaceStage& stage = races_.stage();
  stage.joinTail();   // the last tick's tail reads the sound's lane, which the pause's sound writes below, and the state the pause menu reads (the tick would join it as well, a few microseconds later)
  std::optional<ControlState> live = controls_.controls();
  std::optional<sim::PauseInput> choice;
  pause_.beginSoundTick();   // K8 F1: the menus' sound's tick wraps the pause's step, every race tick (a cue's tail plays out after the pause)
  if (live) {
    *live = mask_.apply(*live);
    const bool escapePressed = live->escape && !escapeHeld_;
    escapeHeld_ = live->escape;
    if (!paused_ && escapePressed) live->start = true;   // in a race Escape is the Start press that pauses (register D1051)
    pause_.feedPads(live, paused_);   // the game's pad driver runs every tick, before the handler; Start still decides in its menu
    if (paused_) {
      choice = gamePauseChoice(pause_, stage.session(), unportedNoted_, failure_);   // None while the menu is up: K5-A's provider (a Start press resumes) is not used
      live->start = false;
      live->second.start = false;   // nobody's Start is a press of the race while its menu is up
    }
  } else {
    pause_.feedPads(std::nullopt, paused_);
    if (paused_) choice = gamePauseChoice(pause_, stage.session(), unportedNoted_, failure_);
  }
  pause_.endSoundTick();   // its block is in the lane before the race's sound renders this tick's
  if (failure_.any()) return leave(flow::ScreenExit::Left);   // (the pause's word is no track: the run ends with the message)
  // The pause's resume leaves the sound page's volumes in force: they are the tick's input (recorded in the replay beside the pause byte and applied by the tick, `stepTick`), so the race plays them from this tick and a replay of it
  // does the same.
  std::optional<core::LiveSoundSteps> heard;
  if (paused_ && choice && choice->choice() == sim::PauseChoice::Resume && record_ != nullptr) heard = soundStepsOf(*record_);
  const TickResult result = stage.tick(live, choice, heard);
  context.random.state = stage.observed().libraryRandom();   // the program's one stream goes on from the race (reads, which the tick's tail may share)
  if (context.shake != nullptr) *context.shake = stage.observed().shake();   // and its one shake pair
  if (result.kind == TickKind::BadInput || result.kind == TickKind::Refused) {
    failure_.set("the race ended: " + result.message);
    return leave(flow::ScreenExit::Left);
  }
  if (result.paused && !paused_) pause_.open();
  paused_ = result.paused;
  switch (stage.observed().outcome()) {
    case sim::RaceOutcome::Running: return flow::ScreenStatus::Running;
    case sim::RaceOutcome::Finished:
    case sim::RaceOutcome::TimeUp: return leave(flow::ScreenExit::Finished);
    case sim::RaceOutcome::Retired: return leave(flow::ScreenExit::Restart);
    case sim::RaceOutcome::Quit: return leave(flow::ScreenExit::Left);
  }
  return flow::ScreenStatus::Running;
}

}  // namespace kamata::host
