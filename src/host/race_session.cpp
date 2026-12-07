#include "host/race_session.h"
#include "host/race_load.h"

#include <string>
#include <utility>

#include "core/race_mode.h"
#include "sim/cars_by_ref.h"
#include "sim/demo_run.h"
#include "sim/dev_win.h"
#include "sim/lap_times_stage.h"
#include "sim/setup.h"
#include "sim/sim_fault.h"

namespace kamata::host {

RaceSession::RaceSession(const SessionSetup& setup, std::unique_ptr<sim::SimData> data, sim::ViewData view)
    : state_(std::make_unique<sim::SimState>()), data_(std::move(data)), view_(std::move(view)), run_(sim::makeViewRun(view_, {.cycleCameraModes = setup.debugCameraCycle, .extraChaseCycle = setup.extraChaseCamera, .rearMirror = setup.view.rearMirror})), setup_(setup), adapter_(makeAdapter()) {}

RaceSession::ResultsFacts RaceSession::resultsFacts() const { return resultsFactsOf(*state_, setup_.config); }

RaceSession::ResultsFacts RaceSession::resultsFactsOf(const sim::SimState& state, const sim::RaceConfig& config) {
  const sim::Race& race = state.race;
  ResultsFacts facts;
  facts.raceMode = static_cast<std::uint32_t>(race.raceMode);
  facts.lapCount = static_cast<std::uint32_t>(race.lapThreshold);
  facts.carCount = static_cast<std::uint32_t>(race.carCount);
  facts.finishRank = static_cast<std::uint32_t>(race.finishRank[0]);
  facts.finishLap = static_cast<std::uint32_t>(race.finishLap[0]);
  facts.raceTime = static_cast<std::uint32_t>(race.lapSums[0]);
  facts.direction = race.reverse;
  facts.course = static_cast<std::uint32_t>(config.surfaceWord);
  for (std::size_t lap = 0; lap < facts.lapTimes.size(); ++lap) facts.lapTimes[lap] = static_cast<std::uint32_t>(race.lapMilliseconds[lap]);
  facts.classWord = static_cast<std::uint32_t>(config.classWord);
  facts.padsHeld = race.padsHeld;
  facts.distance = static_cast<std::uint32_t>(race.finishKey[0]);
  facts.secondFinishLap = static_cast<std::uint32_t>(race.finishLap[1]);
  facts.winner = sim::raceModeOf(race) == core::RaceMode::TwoPlayers ? static_cast<std::uint32_t>(sim::twoPlayerWinner(race)) : 0u;   // as `overlayFacts`: the rule's one home (D1096)
  for (std::size_t k = 0; k < facts.sectorsRun.size(); ++k) {
    facts.sectorsRun[k] = static_cast<std::uint32_t>(race.bestLapSections[k]);
    facts.sectorsShown[k] = static_cast<std::uint32_t>(race.bestSectionSpans[k]);
  }
  const std::uint32_t ref = race.playerList[0];   // 0: no first player
  if (ref != 0 && sim::poolIndexOfRef(ref) < state.cars.size()) {
    const sim::Car& car = state.cars[sim::poolIndexOfRef(ref)];
    facts.playerTravelled = static_cast<std::uint32_t>(car.travelled);
    facts.playerLap = static_cast<std::uint32_t>(car.lap);
  }
  return facts;
}

RaceSession::OverlayFacts RaceSession::overlayFacts() const {
  const sim::Race& race = state_->race;
  const auto carOf = [&](std::size_t player) -> const sim::Car* {
    const std::uint32_t ref = race.playerList[player];
    return ref == 0 || sim::poolIndexOfRef(ref) >= state_->cars.size() ? nullptr : &state_->cars[sim::poolIndexOfRef(ref)];
  };
  OverlayFacts facts;
  facts.raceMode = static_cast<std::uint32_t>(race.raceMode);
  facts.lapCount = static_cast<std::uint32_t>(race.lapThreshold);
  if (const sim::Car* first = carOf(0)) {
    facts.lap = static_cast<std::uint32_t>(first->lap);
    facts.rank = static_cast<std::uint32_t>(first->rank);
  }
  if (const sim::Car* second = carOf(1)) facts.secondLap = static_cast<std::uint32_t>(second->lap);
  facts.winner = sim::raceModeOf(race) == core::RaceMode::TwoPlayers ? static_cast<std::uint32_t>(sim::twoPlayerWinner(race)) : 0u;   // the rule's one home (D1096)
  facts.view = static_cast<std::uint32_t>(run_.demo.mode);
  return facts;
}

std::optional<std::int32_t> RaceSession::playerDistance() const {
  const std::uint32_t ref = state_->race.playerList[0];   // 0: no first player (the demo, a race with no human)
  if (ref == 0 || ref > state_->cars.size()) return std::nullopt;
  return static_cast<std::int32_t>(state_->cars[sim::poolIndexOfRef(ref)].travelled) / 100;   // the game's signed division (`div` by 100)
}

ViewAdapter RaceSession::makeAdapter() const {
  return ViewAdapter(ViewAdapterSetup{.appearance = setup_.appearance,
                                      .sceneCut = setup_.sceneCut,
                                      .scales = CameraScales{view_.camera.projectionYScale},
                                      .hudKind = setup_.hudKind,
                                      .playerCars = setup_.playerCars,
                                      .billboard = view_.draw.billboard,
                                      .glow = view_.draw.glow,
                                      .scenery = view_.scenery,
                                      .classWord = setup_.config.classWord,
                                      .choices = setup_.view,
                                      .draw = &view_.draw});
}

core::Status RaceSession::setUp() {
  try {
    setUpEvents_ = {};
    sim::setup(*state_, *data_, setup_.config, setup_.seed, setUpEvents_);
    startRandom_ = setup_.config.libraryRandom;
  } catch (const sim::SimFault& fault) {
    return core::failed(std::string("the set-up refused the race: ") + fault.what());
  }
  return core::done();
}

core::Outcome<std::unique_ptr<RaceSession>> RaceSession::start(const SessionSetup& setup, std::unique_ptr<sim::SimData> data, sim::ViewData view) {
  using Result = core::Outcome<std::unique_ptr<RaceSession>>;
  if (!data) return Result::failure("the race has no data");
  if (!(view.camera.projectionYScale > 0.0f)) return Result::failure("the game's constants give the camera no projection scale");
  std::unique_ptr<RaceSession> session(new RaceSession(setup, std::move(data), std::move(view)));
  if (const core::Status made = session->setUp(); !made.ok()) return Result::failure(made.error);
  if (const core::Status agree = checkCarModelsAgree(session->setup_.appearance, *session->data_, session->state_->race.carCount); !agree.ok()) return Result::failure(agree.error);   // D82
  return Result::success(std::move(session));
}

core::Status RaceSession::restart() {
  ++setup_.sceneCut;
  state_ = std::make_unique<sim::SimState>();
  run_ = sim::makeViewRun(view_, {.cycleCameraModes = setup_.debugCameraCycle, .extraChaseCycle = setup_.extraChaseCamera, .rearMirror = setup_.view.rearMirror});
  replay_ = {};
  finished_ = false;
  events_.clear();
  adapter_ = makeAdapter();
  previous_ = {};
  current_ = {};
  ticks_ = 0;
  ended_.clear();
  const core::Status made = setUp();
  if (!made.ok()) ended_ = made.error;   // every tick after a failed restart fails with its cause, not with a state that was never set up
  return made;
}

core::Status RaceSession::carryLibraryRandom(std::uint32_t state) {
  if (ticks_ != 0) return core::failed("the library's random state is carried into a race before its first tick, and this one has run " + std::to_string(ticks_));
  state_->libraryRandom = state;
  startRandom_ = state;
  return core::done();
}

core::Status RaceSession::handOverLibraryRandom(std::uint32_t state) { return data_->sound.enabled ? core::done() : carryLibraryRandom(state); }

bool RaceSession::introEnded() const {
  for (const sim::IntroTick& tick : events_.intro)
    if (tick.phase == sim::IntroPhase::Ended) return true;
  return false;
}

core::Status RaceSession::runTick(const std::function<void()>& stepSimulation, bool replayTick) {
  using Result = core::Status;
  if (!ended_.empty()) return Result::failure("the race ended: " + ended_);
  if (ticks_ == 0) {
    events_ = std::move(setUpEvents_);   // what the set-up asked of the sound driver goes out with the first tick's events, ahead of that tick's
    setUpEvents_ = {};
  } else {
    events_.clear();
  }
  try {
    stepSimulation();
  } catch (const sim::SimFault& fault) {
    ended_ = "a function refused at tick " + std::to_string(ticks_) + ": " + fault.what();
    return Result::failure(ended_);
  }
  const core::Status made = adapter_.update(*state_, run_, events_, next_, replayTick);
  if (!made.ok()) {
    ended_ = "tick " + std::to_string(ticks_) + ": " + made.error;
    return Result::failure(ended_);
  }
  previous_ = ticks_ == 0 ? next_ : current_;
  current_ = next_;
  ++ticks_;
  return core::done();
}

TickHashes RaceSession::hashes() const { return {sim::stateHash(*state_), sim::eventsHash(events_)}; }

core::Outcome<TickHashes> RaceSession::hashed(const core::Status& made) const {
  if (!made.ok()) return core::Outcome<TickHashes>::failure(made.error, made.kind);
  return core::Outcome<TickHashes>::success(hashes());
}

core::Status RaceSession::stepWithTape(sim::TickInput input, bool replayRequested) {
  input.replay = &replay_;
  input.replayRequested = replayRequested;
  const bool replayTick = replayRequested || replay_.playing;   // the Replay's start (`0x216408`) or a tick of its handler (`0x216620`)
  return runTick([&] { sim::stepViewedRaceTick(*state_, *data_, view_, run_, setup_.setups, input, events_); }, replayTick);
}

std::optional<std::string_view> RaceSession::devWin() {
  const std::optional<std::string_view> refused = sim::devWinRace(*state_, *data_);
  if (!refused) devWon_ = true;
  return refused;
}

core::Status RaceSession::stepUnhashed(const sim::TickInput& input) {
  const core::Status made = stepWithTape(input, false);
  if (made.ok() && !replay_.playing && outcome() == sim::RaceOutcome::Finished) finished_ = true;
  return made;
}

core::Outcome<TickHashes> RaceSession::step(const sim::TickInput& input) { return hashed(stepUnhashed(input)); }

core::Outcome<TickHashes> RaceSession::startReplay(const sim::TickInput& input, bool fromResults) {
  if (!replayStartable()) return core::Outcome<TickHashes>::failure("the replay cannot start: the race has not been left, has no recording or one is playing");
  sim::TickInput start = input;
  start.replayFromResults = fromResults;
  return hashed(stepWithTape(start, true));
}

core::Outcome<TickHashes> RaceSession::stepReplay(const sim::TickInput& input) {
  if (!replay_.playing) return core::Outcome<TickHashes>::failure("no replay is playing");
  return hashed(stepWithTape(input, false));
}

core::Outcome<bool> RaceSession::stepDemo(const sim::TickInput& input, bool start) {
  bool over = false;
  const sim::DemoClockMode mode = isPreview() ? sim::DemoClockMode::Preview : sim::DemoClockMode::Attract;
  const core::Status made = runTick([&] { over = sim::stepDemoRaceTick(*state_, *data_, view_, run_, setup_.setups, input, events_, start, mode); });
  if (!made.ok()) return core::Outcome<bool>::failure(made.error);
  return core::Outcome<bool>::success(over);
}

bool RaceSession::isPreview() const { return setup_.config.mode == core::RaceMode::Demo && setup_.config.classWord == kPreviewClassWord; }

void RaceSession::endPreview() { sim::beginDemoFadeOut(run_.clock); }

}  // namespace kamata::host
