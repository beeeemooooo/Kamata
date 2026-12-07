#pragma once
// A race as the host runs it (K3 plan 3.9): the state `sim::setup` makes from the loader's data, ticked with `sim::stepViewedRaceTick` over the inputs the caller gives, the
// view adapter's facts for each tick, and the two ticks' facts a frame interpolates. The inputs come from outside (a replay now, the controllers later): the session reads no
// file and no clock, so two sessions given the same data, start and inputs give the same states, events and facts. It reaches the view only through the adapter's facts.
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "core/outcome.h"
#include "core/status.h"
#include "core/live_sound_steps.h"
#include "host/sound_steps.h"
#include "host/view_adapter.h"
#include "host/view_choices.h"
#include "sim/events.h"
#include "sim/race_config.h"
#include "sim/race_run.h"
#include "sim/replay_step.h"
#include "sim/sim_data.h"
#include "sim/race_outcome.h"
#include "sim/sim_state.h"
#include "sim/sound_state_open.h"
#include "sim/view_run.h"

namespace kamata::host {

// What one tick left, by hash: the whole state (`sim::stateHash`) and the tick's events (`sim::eventsHash`). The replay hash of a run is these, chained in order.
// What the race starts from, beyond the data: the words `sim::setup` takes, the players' pad setups, how the cars are drawn (the host's choice, like the paint) and the HUD kind.
struct SessionSetup {
  sim::RaceConfig config;
  std::uint16_t seed = 0;
  sim::PadSetups setups{};
  std::array<CarAppearance, sim::kMaxRaceCars> appearance{};
  view::CutGeneration sceneCut = 0;   // the host's count of races started: a new race gets a larger one, so that the renderer sees the cut
  std::int32_t hudKind = 0;
  std::array<HudCar, sim::kPlayerSpecCount> playerCars{};   // the players' cars (the menu's class and variant words): the HUD's records carry them
  ViewChoices view;                   // ours: what the picture shows beyond the game's (the player's kamata.ini choices, host/view_choices.h); no part of the race
  bool debugCameraCycle = false;      // OURS (the host's KAMATA_DEBUG_CAMERA_CYCLE for a race the player plays, `RaceSource::cameraCycle`): the view button cycles the race camera's modes (`sim::ViewRun::cycleCameraModes`), for this race and its restarts
  bool extraChaseCamera = false;      // OURS (the race start's, `RaceStart::extraChaseCamera`): the view button has the extra chase camera (`sim::ViewRun::extraChaseCycle`), for this race and its restarts
};

struct TickHashes {
  std::uint64_t state = 0;
  std::uint64_t events = 0;
};

class RaceSession {
 public:
  // Sets the race up (`sim::setup`) over `data`; `view` is what the viewed run reads beside it. Fails, saying so, for data or a start the set-up refuses, or a game that gives the camera no scale.
  static core::Outcome<std::unique_ptr<RaceSession>> start(const SessionSetup& setup, std::unique_ptr<sim::SimData> data, sim::ViewData view);

  // One tick over `input`. A tick the simulation or the adapter refuses ends the race: the message says which tick and why, and every later call fails the same way.
  // The session hands its own tape (`sim::ReplayRun`) to every tick, so that the race records itself as the game's recorder does (D1108: a record beside the state, in no hash).
  core::Outcome<TickHashes> step(const sim::TickInput& input);
  // `step` without the hashes: the tick's simulation and its adapter facts only. The state and events hashes of the tick just run are `hashes()`, which may be taken later (even on another thread: nothing changes the
  // state or the events before the next tick), so the host's tick can leave the hashing to its tail (`runTickTail`). Refused as `step` is.
  core::Status stepUnhashed(const sim::TickInput& input);
  // The hashes of the state and the events as they stand (the last tick's): what `step` returns. Reads only.
  TickHashes hashes() const;

  // OURS, a developer's tool (`--dev-win-key`, register D2013): makes the race a win for the first player before the next tick (`sim::devWinRace`). Nothing changes and the reason is returned when the race cannot be won so
  // (not racing, paused, a mode with no finish by laps); the caller says it. The tape holds the race as driven, so a Replay of the won race would play that drive for the recording's whole limit (ten minutes) and
  // not the win: the Replay is not offered for it (`replayOffered`), as for a time-up, and the results follow the finish at once.
  std::optional<std::string_view> devWin();

  // The game's Replay after a race (K6 H1c, D1126): the results' choice is `startReplay` (the tick `0x216408` runs; it draws nothing), then `stepReplay` is one tick of the replay handler (`0x216620`) over
  // `input`, whose pads give the Start and the view buttons (the cars' words come from the tape). The replay ends on its own: the handler's fade is over, and the race is left again as the original returns to the results.
  // `startReplay` asks only for what the simulation needs (`replayStartable`: the race has been left, a recording has begun, none is playing): the oracle's recordings start a Replay after a time-up too
  // (V3, tests/v1/replay_playback.cpp). `stepReplay` is refused unless a replay is playing.
  // Whether the Replay is OFFERED to the player is the menus' rule, `replayOffered`, which `RaceStage::startReplay` enforces: only a race that ended in a finish (a time-up, a retire and a quit have none: the game's
  // menus offer REPLAY only at the finish) and while no replay plays; it stays offered after a replay, whose own end rewrites the exit word.
  bool replayStartable() const { return sim::raceHasLeft(*state_) && replay_.tape.begun() && !replay_.playing; }
  bool replayOffered() const { return finished_ && !devWon_ && replayStartable(); }
  bool replayPlaying() const { return replay_.playing; }
  const sim::ReplayTape& replayTape() const { return replay_.tape; }   // read only: the checks of the tape against the pad driver's words (tests/v1/replay_playback.cpp)
  const sim::ViewRun& viewRun() const { return run_; }   // read only: the checks (the replay camera's view, tests/v1/replay_playback.cpp)
  core::Outcome<TickHashes> startReplay(const sim::TickInput& input, bool fromResults);   // `fromResults`: the results' REPLAY choice, not the analysis replay (`sim::TickInput::replayFromResults`)
  core::Outcome<TickHashes> stepReplay(const sim::TickInput& input);

  // One tick of the demo race of the attract (`sim::stepDemoRaceTick`, docs/behaviour/flow.md 5.4): the same refusal rules as `step`; `start` is the pad's Start held. The race must be a demo (mode 8).
  // Returns whether the tick was the demo's last (its clock ended, or `start` was held). It makes no hashes (`stepUnhashed`'s rule: the flow's demo screen reads none, K10 demo race); `hashes()` gives the tick's after it.
  core::Outcome<bool> stepDemo(const sim::TickInput& input, bool start);
  // The music player's preview (the demo with hub +0xC = 1, `0x20005`; docs/behaviour/menus/music_player_room.md): its clock has no Start end and no limit, and its one end is `endPreview`, the player's answer
  // -99 (the fade out, 0x78 ticks). `demoClock` is the wrapper's clock as the last tick left it.
  static constexpr std::int32_t kPreviewClassWord = 1;
  bool isPreview() const;
  void endPreview();
  const sim::DemoClock& demoClock() const { return run_.clock; }
  // The preview's generator after the player's own draws between two ticks (the game has one `rand`: the player's shuffles and clip choices draw from the stream the demo camera draws from).
  void sharePreviewRandom(std::uint32_t state) { state_->libraryRandom = state; }

  // Starts the race over from its start state (`sim::setup` on a fresh state, the picture's records and the adapter new, the tick count 0), as the game's loader does at each demo: the data and the setup words
  // are kept, the scene-cut count is one larger so that the renderer sees a cut. Fails, saying so, when the set-up refuses (it did not before).
  core::Status restart();

  // The state of the C library's `rand` the race starts from, when the screens before it have drawn from it (src/flow carries one stream through them). Only before the first tick;
  // fails after it.
  core::Status carryLibraryRandom(std::uint32_t state);
  // What the lead-in does at the race's first tick: `carryLibraryRandom`, except for a race with sound tables, which starts from the generator as its own sound loader left it (the original's load
  // reseeds it, D678: `libraryRandomAtStart`), so the screens' stream is not carried into it.
  core::Status handOverLibraryRandom(std::uint32_t state);
  // The camera path's shake pair the screens before the race left, and the one the race leaves (`flow::ScreenContext::shake`); the race's view run keeps it meanwhile.
  void carryShake(const core::ShakePair& pair) { run_.shake = pair; }
  const core::ShakePair& shake() const { return run_.shake; }

  const SessionSetup& setup() const { return setup_; }          // what the race was set up with: the words `sim::setup` took (a recording of the race starts from these)
  std::uint32_t libraryRandomAtStart() const { return startRandom_; }   // the state of the C library's `rand` the race began from: the set-up's, or the one the screens before it carried in
  std::uint64_t ticks() const { return ticks_; }                 // the ticks that completed
  sim::RaceOutcome outcome() const { return sim::raceOutcome(*state_); }   // Running until the race has been left (a finish, the time limit, a retire or a quit): then it is not stepped again
  bool introEnded() const;                                       // whether the last tick ended the race-start flyover: the countdown starts with the next tick
  const sim::Events& events() const { return events_; }          // the last tick's events (the sound adapter reads the sound ones)
  // The start signal's record after the last tick, its counter (0x334AC0) among the words: the ticks `0x221528` has run since the course's load. A restart is a new load, so it starts over (`restart`).
  const sim::StartSignal& startSignal() const { return run_.signal; }
  // The words the game's pause reads of the race (K8 H3, register D1630): the mode's word, the pad port that paused, the laps (`lapThreshold`, hub +0x2C), the direction (`reverse`), the lap times and the count of laps with a time plus one.
  // The course, the places and the result word are not in the simulation's record and are left 0.
  struct PauseFacts {
    std::uint32_t raceMode = 0, port = 0, lapCount = 0, direction = 0, lapRecordCount = 0;
    std::array<std::uint32_t, 64> lapTimes{};
  };
  PauseFacts pauseFacts() const {
    const sim::Race& race = state_->race;
    PauseFacts facts;
    facts.raceMode = static_cast<std::uint32_t>(race.raceMode);
    facts.port = static_cast<std::uint32_t>(race.pauser);
    facts.lapCount = static_cast<std::uint32_t>(race.lapThreshold);
    facts.direction = race.reverse;
    std::uint32_t timed = 0;
    for (std::size_t lap = 0; lap < facts.lapTimes.size(); ++lap) {
      facts.lapTimes[lap] = static_cast<std::uint32_t>(race.lapMilliseconds[lap]);
      if (race.lapMilliseconds[lap] != 0) timed = static_cast<std::uint32_t>(lap) + 1;
    }
    facts.lapRecordCount = timed + 1;
    return facts;
  }
  // The words the game's results read of the race (K8 H4, docs/status/k8/h4.md 1; `ui::menu::RaceFacts`), from the record once the race has ended: `lapCount` the laps (`lapThreshold`, 0x1DBFD0C), `carCount` the
  // race's cars (0x1DBFD14, which U2b's `RaceFacts::position` names), `finishRank` and `finishLap` the first player's (0x1DC09F4, 0x1DC09FC), `raceTime` the first player's lap sum (`lapSums[0]`, 0x1DC098C), the lap
  // times (the first 64) and the direction; `course` the course group the race was set up with (hub +0x18, 0x1DBFCF8: `RaceConfig::surfaceWord`, which the start block makes equal to the loader's group; K8 R8).
  struct ResultsFacts {
    std::uint32_t raceMode = 0, lapCount = 0, carCount = 0, finishRank = 0, finishLap = 0, raceTime = 0, direction = 0, course = 0;
    std::array<std::uint32_t, 64> lapTimes{};
    // Playtest 3 (the other modes' results): the class word (hub +0xC: the duel's opponent), the pause word (0x1DC0150), and the first player's car's distance (+0x1FC, the free run's figure) and lap word (+0x204).
    std::uint32_t classWord = 0, padsHeld = 0, playerTravelled = 0, playerLap = 0;
    // D1948 (the words the finish stores and the lap-time stage keeps, all of the sim already): the race's end keys of the first player (`finishKey[0]`, 0x1DC0A0C: the 99 trial's distance run), the second
    // player's lap word (`finishLap[1]`, 0x1DC0A00), the two-player winner (0x1DC0B6C, 0 outside race mode 6), the best lap's three sector times (0x1DC0998) and the three sector words the page shows (0x1DC04B4).
    std::uint32_t distance = 0, secondFinishLap = 0, winner = 0;
    std::array<std::uint32_t, 3> sectorsRun{}, sectorsShown{};
  };
  ResultsFacts resultsFacts() const;
  // The same words of any state (a test sets them by hand: the two-player winner, the sections), with the race's set-up for the course and class words.
  static ResultsFacts resultsFactsOf(const sim::SimState& state, const sim::RaceConfig& config);
  // The words the replay's overlay (K8 RP, `0x25F870`) reads of the race, as the replay's last tick left them: the mode, the laps (`lapThreshold`), the first player's car's lap word and rank (+0x204 and +0xC64 of
  // `playerList[0]`: the game reads the lap through `*0x1DBFD18`, the same car outside the demo), the second player's car's lap word, the two-player race's winner flag (`0x1DC0B6C`: the race's end sets it to 1 when
  // player 1's place is not worse than player 0's, race-flow.md 3; 0 in the other modes) and the replay camera's view (`0x1D691C0`, `ViewRun::demo`).
  struct OverlayFacts {
    std::uint32_t raceMode = 0, lapCount = 0, lap = 0, rank = 0, secondLap = 0, winner = 0, view = 0;
  };
  OverlayFacts overlayFacts() const;
  // The first player's distance as the race's end hands it to the career's odometer (`0x2144C0`: `0x24D008(car +0x1FC / 100)`), and the race mode the odometer's call tests (K8 H4, closes D1631).
  // None for a race with no first player (the game makes no call then).
  std::optional<std::int32_t> playerDistance() const;
  std::uint32_t raceMode() const { return static_cast<std::uint32_t>(state_->race.raceMode); }
  std::uint32_t libraryRandom() const { return state_->libraryRandom; }     // the C library's `rand` state the race has left: the screens after it go on from it
  const sim::SimState& state() const { return *state_; }         // read only: the checks that hash the state by its fields (tests/host_race_layout_test.cpp)
  const sim::SimData& data() const { return *data_; }            // what the race was loaded with (the results' facts read the lap tables and the place limit)
  // The options' volume settings in force (the bytes at 0x334380, effects, voice, music). They are the one field of the data a session changes after the load, and only here, between ticks, from what the tick's input
  // says (the pause's sound page, recorded in the replay file: `stepTick`), so a replay changes them at the same ticks.
  core::LiveSoundSteps soundSteps() const { return {data_->sound.rampLevels.selector[0], data_->sound.rampLevels.selector[1], data_->sound.rampLevels.selector[2]}; }
  // `0x2993E0` for the three ramps: the words change and the ramps take their new step's level at once (`sim::applyOptionLevels`, as the menus' sound does). Refused, changing nothing, for a step beyond the tables.
  core::Status useSoundSteps(const core::LiveSoundSteps& steps) {
    if (const core::Status applied = applySoundSteps(data_->sound.rampLevels, steps); !applied.ok()) return applied;
    sim::applyOptionLevels(state_->sound, data_->sound);
    return core::done();
  }
  const view::FrameFacts& current() const { return current_; }    // the facts of the last tick (before the first, the default facts)
  const view::FrameFacts& previous() const { return previous_; }  // the tick before it (equal to `current` after the first)

  RaceSession(const RaceSession&) = delete;   // `adapter_` points into `view_`: a copy or a move would leave it dangling
  RaceSession& operator=(const RaceSession&) = delete;

 private:
  RaceSession(const SessionSetup& setup, std::unique_ptr<sim::SimData> data, sim::ViewData view);

  core::Status stepWithTape(sim::TickInput input, bool replayRequested);   // `input` with the session's tape (and the Replay's start asked for or not), one viewed race tick
  core::Status setUp();   // `sim::setup` over the state and the data, keeping its events for the first tick
  // The tick `step` and `stepDemo` share: the refusal bookkeeping, then the adapter's facts (`replayTick`: a tick of the game's Replay, `ViewAdapter::update`) and the hashes.
  core::Status runTick(const std::function<void()>& stepSimulation, bool replayTick = false);
  core::Outcome<TickHashes> hashed(const core::Status& made) const;   // `made`'s failure, or a success with `hashes()`
  ViewAdapter makeAdapter() const;

  std::unique_ptr<sim::SimState> state_;
  std::unique_ptr<sim::SimData> data_;
  sim::ViewData view_;
  sim::ViewRun run_;
  sim::Events events_;
  bool finished_ = false;     // a race tick ended in a finish (`RaceOutcome::Finished`): latched, as the replay's own end changes the exit word
  bool devWon_ = false;       // the developer's win key ended the race (`devWin`): no Replay is offered for it
  sim::ReplayRun replay_;     // the tape of the race and the Replay's phase: records beside the state (replay_step.h)
  sim::Events setUpEvents_;   // what `sim::setup` made, held until the first tick hands it out with that tick's events
  SessionSetup setup_;
  ViewAdapter adapter_;
  view::FrameFacts previous_, current_;
  view::FrameFacts next_;   // the adapter fills this, so that a refused tick leaves the two above as they were (and no frame is on the stack)
  std::uint64_t ticks_ = 0;
  std::uint32_t startRandom_ = 0;
  std::string ended_;   // why the race ended (a refused tick); empty while it runs
};

}  // namespace kamata::host
