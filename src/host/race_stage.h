#pragma once
// Everything race-scoped (race-flow-host.md 3): the race as prepared (session, frames, sound), the replay hash chain of its ticks, the recording of the pad samples they consumed and the controller's motors. One
// stage is one race: a restart and a quit replace it (`PlayerStage` loads the next one at run time, behind the Loading screen). Not movable: the observers refer to the race it holds.
#include <cstdint>
#include <optional>
#include <vector>

#include "core/outcome.h"
#include "host/control_state.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/rumble.h"
#include "host/tail_worker.h"
#include "host/tick_observer.h"
#include "host/tick_observers.h"
#include "sim/pause_choice.h"

namespace kamata::host {

class RaceStage {
 public:
  // `rumble` is the controller's motors (null: none); `record` makes the stage record its race. `devWinKey` (`--dev-win-key`, register D2013): the developer's win key of the controls ends the race as a win
  // (`RaceSession::devWin`), once, with a line on standard output; the race is then not recorded (`recordedTicks` is 0 and `recording` fails): its pad samples would not replay it. A race run from a replay file takes no key.
  RaceStage(PreparedRace race, RumbleSink* rumble, bool record, bool devWinKey = false);
  RaceStage(const RaceStage&) = delete;
  RaceStage& operator=(const RaceStage&) = delete;

  // One tick over `live`'s controls (none: idle pads, a run that must be reproducible) and the pause menu's choice (none: K5-A's provider). The observers are told when it ran. The tick is `stepTickCritical`; its tail
  // (`runTickTail`) is handed to the stage's worker and runs until the next call that joins it (`joinTail`), so the result is the tick's and its hashes and sound are not yet in the chain.
  // `steps`: the options' volume steps the pause menu leaves in force when it resumes (none: the source's, a replay's record); applied and recorded by the tick (`stepTick`).
  TickResult tick(const std::optional<ControlState>& live, std::optional<sim::PauseInput> pause, std::optional<core::LiveSoundSteps> steps = std::nullopt);
  // The game's Replay of this race (K6 H1c, D1126; offered by `RaceSession::replayOffered`), from the tape the session made (a race that ran from a replay file has its own tape all the same: the session's pad words).
  // `startReplay` is the results' choice (the tick that restores the cars), `tickReplay` one tick of the replay handler over `live`'s controls (Start and the view buttons; the cars' words come from the tape); the end is
  // `!session().replayPlaying()`. The observers, the recording and the race's hash chain see none of them. The fade and the sound are the game's (K8 RP): a replay tick's sound goes through the race's own `RaceSound`, which writes it to the output.
  TickResult startReplay(const std::optional<ControlState>& live);
  TickResult tickReplay(const std::optional<ControlState>& live);
  // Which replay the next `startReplay` starts: the results' REPLAY choice (`true`: the game's 0x1DD2544, which colours the fade in black outside a Grand Prix) or the analysis replay after a finish. Set by the results screen and consumed by `startReplay` (a request left unread never colours a later replay).
  void askReplay(bool fromResults) { replayFromResults_ = fromResults; }
  // The ticks of the current or last Replay (its start included): 0 before this race's first Replay (each `startReplay` counts again from its start tick).
  std::uint64_t replayTicks() const { return replayTicks_; }
  // The wheel's force feedback (host/wheel_ffb.h): the tick's car snapshot goes to `sink` after every tick, and an
  // inactive one when the stage closes. The stage is made before the window's backend exists, so the run sets it here
  // (one call; later calls are ignored). Null is the headless and test default: no wheel.
  void useFfbSink(FfbSink* sink);

  // The race is over or the run ends: the observers are told once (the controller stops vibrating, the wheel goes to rest).
  void close();

  // The session to change (or to ask anything of, as the callers of the non-const one do): after the last tick's tail, which reads the state and the events (`joinTail`). The picture's and the screens' per-picture
  // reads use `observed`, which does not wait: reads share the tail's reads. The invariant (nothing changes the session, the sound or the chain while the tail runs) is kept by these access paths, not by checks in the
  // mutators: `session()`, `sound()`, `mixSoundLane`, `tick`, the replay's ticks and `close` all join first (a debug build asserts it where a tick starts).
  RaceSession& session() {
    joinTail();
    return *race_.session;
  }
  const RaceSession& session() const { return *race_.session; }
  const RaceSession& observed() const { return *race_.session; }   // read only, no wait
  FrameBuilder& frames() { return *race_.frames; }
  const RaceSource& source() const { return race_.source; }
  // The race's sound, after the last tick's tail (`joinTail`): the engine is then at rest and the caller may touch it. A failure of the tail is thrown here.
  RaceSound* sound() {
    joinTail();
    return race_.sound.get();
  }
  // K8 F1 (D1886): `RaceSound::mixIn` for a caller that does not include the race's sound (the race's screen); false when the race has no sound.
  bool mixSoundLane(std::vector<std::int16_t>* lane);
  std::uint64_t ticks() const { return ticks_; }
  bool closed() const { return closed_; }   // the race is over or left: `close` has been called
  // The chain of the ticks run, after the last tick's tail (`joinTail`).
  const HashChain& replay() const {
    joinTail();
    return replay_;
  }
  // Waits for the tail of the last tick (the state and events hashes into `replay`, the sound's block: `runTickTail`), which runs on the stage's worker beside the picture's work (K10 deck pacing). Every touch of the sound
  // or the chain, and the next tick, come after it: `tick`, `startReplay`, `tickReplay`, `close`, `sound`, `mixSoundLane`, `replay` and the non-const `session` call it themselves, so a caller that goes through the stage never has to. One caller
  // does anyway: the race screen at the top of its step, because the pause's sound writes the lane that `RaceSound::step` reads (the screen holds the lane, not the stage's sound) before any of those is called. A failure of the tail
  // (an exception) is thrown here, on the caller's thread, once. Costs nothing when no tail runs.
  void joinTail() const { tail_.wait(); }
  // The recording's bytes and tick count (none when the stage does not record).
  std::size_t recordedTicks() const { return recording_ && !devWon_ ? recording_->ticks() : 0; }
  bool devWon() const { return devWon_; }   // the developer's win key ended this race
  core::Outcome<std::vector<std::uint8_t>> recording() const;

 private:
  PreparedRace race_;
  HashChain replay_;
  std::uint64_t ticks_ = 0;
  std::optional<SessionRecorder> recording_;
  std::optional<RumbleObserver> motors_;
  std::optional<FfbObserver> steeringForce_;   // ours: the wheel's torque model's snapshot
  std::vector<TickObserver*> observers_;
  bool closed_ = false;
  std::uint64_t replayTicks_ = 0;   // the replay's ticks, apart from `ticks_` (the race's)
  bool replayFromResults_ = false;  // `askReplay`
  bool devWinKey_ = false;          // the run was started with --dev-win-key (and this race plays from the controls)
  bool devKeyHeld_ = false;         // the key was down at the last tick: a press is one win
  bool devWon_ = false;             // the key won this race
  mutable TailWorker tail_;         // last: it ends first, after its job, while the race the job reads still exists

  TickResult replayTick(const std::optional<ControlState>& live, bool start);
  void pressDevWin();   // the developer's key went down: the session's win, and the line that says what it did
};

}  // namespace kamata::host
