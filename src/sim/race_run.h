#pragma once
// One tick of a race as a host runs it (docs/behaviour/pads.md 5, docs/behaviour/rules.md 1): the pad step of the original's loop (pad_driver_stage.h), then the
// race's tick (`stepRace`), and for a run that follows the picture the view's side (`stepView`: the camera, the draw selection, the particle permission). What the host gives each tick is `TickInput`: the two players' pad samples, the main loop's frame word. The race-start flyover's clock runs in the tick itself (intro_stage.h), so a headless run starts its countdown too. The simulation reads nothing else from outside: the state, the data, the players' setups and this input make the run, so two runs
// given the same ones give the same states (the replay file will hold exactly these: K3 S2 slice 2b).
#include <cstdint>
#include <optional>

#include "sim/car_sound_step.h"
#include "sim/events.h"
#include "sim/pad_driver_stage.h"
#include "sim/pause_choice.h"
#include "sim/race_mode_rules.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sound_report.h"
#include "sim/sound_stream.h"
#include "sim/view_run.h"

namespace kamata::sim {

struct ReplayRun;   // the replay tape and the handler's phase (replay_step.h)

struct TickInput {
  PadSamples pads;                // the controllers of the two players
  std::uint32_t frameWord = 0;    // the main loop's frame number (`GlobalWords::frameWord`, which the wheel particles read)
  StreamProgress streamProgress;  // what the mixer said of the streams since the last tick: pages consumed, slots prepared and finished (sound_stream.h; all zero when nothing streams)
  PauseInput pause;  // the pause menu's result in a tick the race is paused (race_pause_stage.h); ignored when it is not
  SoundReport soundReport;        // what the mixer said of each voice in reply to the previous tick's commands (all silent when nothing plays: sound_report.h)
  bool replayRequested = false;   // the replay's start (0x216408, the host's, as `pause` is): this tick starts it, not a race tick; needs `replay`
  bool replayFromResults = false; // with `replayRequested`: the start is the results' REPLAY choice (0x212DA8 case 3, which sets 0x1DD2544), not the analysis replay that follows a finish
  // The caller's replay record, beside the state (replay_step.h; a handle, not a value: it is the caller's and outlives the tick, as `Events` does, and the host's `RaceSession::step` hands the input through to this function). Given, the race records into its tape;
  // a tick of a playing replay is the replay handler's (0x216620) and not the race's; `replayRequested` starts it. None: no tape, and a playback is refused.
  ReplayRun* replay = nullptr;
};

// Runs one tick over a state `setup` made (or a tick before made). `listener` is what the cars' sound hears the tick with (car_sound_step.h) and has no default: a caller says
// where the listener is (`stepViewedRaceTick` gives the camera's, a lockstep run the recording's) or says there is none (`std::nullopt`: the cars' sound is not run, as the demo's
// tick does, D698). With `input.replayRequested` the tick is the start of the game's replay (`startReplay`) and with a playing `input.replay` it is the replay handler's tick (`stepReplayHandler`); otherwise the race's. Throws `SimFault` as `stepRace` does.
void stepRaceTick(SimState& state, const SimData& data, const PadSetups& setups, const TickInput& input, const std::optional<CarSoundInput>& listener, Events& events);

// `stepRaceTick` for a silent state's tick (the demo's, the replay handler's): the cars' sound hears the listener the tick before stored (`run.camera`, silent_listener.h), and the demo camera's two notice
// bytes are lent to the listener record around it and taken back after (the camera sets them, the sound reads and clears them: silent_listener.h `lendNotices`).
void stepSilentRaceTick(SimState& state, const SimData& data, const PadSetups& setups, const TickInput& input, ViewRun& run, Events& events);

// A run that follows the picture's side too (K3 S4, docs/behaviour/draw-select.md 1): after the tick the race camera (`stepCamera`) and the draw selection
// (`stepDrawSelection`) run, in the original's order, and the cars the draw handed to the car pass get their particle permission (`grantParticles`), the one word of the
// state the draw writes and the next tick's update reads, and the cars' light trails get their entries (`stepLightTrails`: the levels and the ring's counter are the update's state too). The camera and the selection are held beside the state (`ViewRun`, view_run.h) and read data beside `SimData`
// (`ViewData`), so `stepRaceTick` and the K1 hashes stay what they were. The scenery's positional sound (`stepSceneryWithSound`, D2038) also writes the state's sound and draws its library generator:
// a run without the view side (`stepRaceTick` alone, `v1_replay_playback --diff-sim-only`'s twin) differs from a viewed run in `SimState::sound` and `libraryRandom` by design.

// Whether `stepView` runs for this state: not for a demo or a replay (`Race::silence` nonzero). A demo has `stepDemoRaceTick`; a tick of a playing replay is given `stepReplayView` by `stepViewedRaceTick` (replay_run.h).
inline bool isViewed(const SimState& state) { return state.race.silence == 0; }

// Whether the race has its second view this tick: the two-player race from its countdown on (`0x212608` makes the view count 2 when the game's mode is not 0, docs/behaviour/view.md 10).
inline bool hasSecondView(const SimState& state) { return raceModeOf(state.race) == core::RaceMode::TwoPlayers && state.race.gameMode != 0; }

// Whether the one-player race shows its rear mirror this tick (`0x212608`: the view count 1 when the option word is set, past the flyover, not two players, in the view from the car; the look back keeps it).
// Ours to switch on (`ViewRun::rearMirror`). The demo and the replay run other handlers: never there.
inline bool hasMirrorView(const SimState& state, const ViewRun& run) {
  return run.rearMirror && raceModeOf(state.race) != core::RaceMode::TwoPlayers && state.race.playerCount == 1 && state.race.gameMode != 0 && state.race.silence == 0 && run.camera.mode == kDriverCamera;
}

// The view's side of a tick, over the state the tick ended in: the race camera, the draw selection and the grant of the particle permission. For a state that is not viewed
// (`isViewed`) it does nothing: the `ViewRun` stays as it was and the cars' permission is what the update left (0), which is not the original's
// (docs/behaviour/draw-select.md 3). While the race is before its countdown (`gameMode` 0) the camera is the flyover's, posed from the tick's clock step `clock` (`Events::intro`; a state with none is refused). Throws `SimFault` as the camera and the selection do (the camera's modes 0 to 3 are ported, the follow camera, mode 4, is not).
// The view button's rule is the run's (`ViewRun::cycleCameraModes`, the host's per-race debug option; else `ViewRun::extraChaseCycle`, the player's extra chase camera; neither: the game's toggle).
void stepView(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, std::optional<IntroTick> clock);

// `stepRaceTick`, then `stepView`, then, for a viewed state, the log of the sparks' bursts (`stepSparkLog`, from the tick's `events`: the host clears them between ticks) and the scenery objects (`stepScenery`, then `lightScenery`, docs/behaviour/scenery-objects.md). Throws `SimFault` as the first two do, and for a scenery step that cannot go on.
void stepViewedRaceTick(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const TickInput& input, Events& events);

}  // namespace kamata::sim
