#pragma once
// The game's Replay (K6 M3a, docs/research/k6-modes.md 4): a re-simulation, not a stored playback. The recorder is the race's own tick (it fills the `ReplayTape` while the input mode is 2:
// race_step.h); this file is the other half, the handler the results' REPLAY button starts:
//   startReplay        0x216408 and the restore of 0x215EB0 (mode 5): the car pool goes back to what the tape saved at the race's start, and nothing else of the world: stream A, the C library's
//                      random state, the lap tables and the sound are what the race left. The input mode becomes 7 (playback), the game's mode words are those of the start (0x1DC0140 and 0x1DC0144
//                      2, the frame counter 0x1A5), the pool of particles is cleared (0x208B68) and the flyover's clock reset (0x240F68).
//   stepReplayHandler  0x216620's simulation parts, in its order: the wait word, the particles (0x2090B8), the update tree (0x2045E8) reading the players' words from the tape, the rules of the
//                      demo and the replay (0x215668), the recording's clock (0x2161F8: the playback's position), the start signal's input (0x221528, below), the handler's fade (0x2162A8)
//                      and the mode machine (0x212118).
// The fade's fill and the sound (the start's resets, ramps and music, the fade-out's ramps and the end of the sound) are K8 RP's (replay_flow_stage.h, replay_sound_stage.h).
// The start signal (0x221528 calls 0x2210C8, start_signal.h): the handler reads its words where the game calls it, after 0x2161F8 and before 0x2162A8 and 0x212118 (at the replay's first tick
// 0x212118 moves the mode word from 2 to 3, and the oracle's signal took the mode 2 branch: k6-replay-gp tick 4262), into `ReplayRun::signalInput`; the view side steps `ViewRun::signal` with it.
// The counter 0x221528 adds after the call (0x334AC0) is `StartSignal::counter`, stepped with the signal here and in the race: it goes on counting through the replay (nothing resets it but the course's load).
// Not in it: the recorder's own start (0x216188 never runs in the replay), the pause, the HUD driver, the time limit and the leave, and the overlay (0x25F870, the host's GameReplayOverlay).
// The cameras and the view side of a replay tick are `stepReplayView` (replay_run.h, K6 M3b, D1114).
// A tick of the replay is run by `stepRaceTick` when the `TickInput` carries a `ReplayRun` that is playing.
#include "sim/events.h"
#include "sim/replay_flow_stage.h"
#include "sim/replay_tape.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sound_report.h"
#include "sim/start_signal.h"

namespace kamata::sim {

// The tape and the handler's phase, held by the caller beside the state (the host's race, a lockstep tool, a test); `playing` says a tick is the replay handler's, not the race's.
struct ReplayRun {
  ReplayTape tape;
  ReplayPlayer player;
  bool playing = false;
  IntroFade fill;   // the fill of the last tick: `0x216408`'s whole screen in the start's colour at 0x80, then `0x216620`'s `replayFade` (the view's, through `ViewRun::handlerFade`)
  StartSignalInput signalInput;   // the last handler tick's words for 0x2210C8, read where 0x216620 calls 0x221528 (the view's `ViewRun::signal` is stepped with them; 0x216408 neither steps nor resets it)
};

inline constexpr std::int32_t kReplayStartFrame = 0x1A5;   // 0x216408 stores it as the frame counter (the race's own start is 0x1A4)

// Starts the Replay (made by the caller over the state of a race that has ended: `TickInput::replayRequested`): the analysis replay after a finish, or the results' REPLAY choice when `fromResults`
// (the game's 0x1DD2544, which only the choice sets and the race's recording start clears). Its calls on the sound go to `events`. Throws `SimFault` when a replay is playing already or the tape
// holds no recording (the race never reached its start).
void startReplay(SimState& state, const SimData& data, Events& events, ReplayRun& run, bool fromResults);

// One tick of the replay handler; the pad driver's step and the sound's run before it as before the race's handler (`stepRaceTick`). Throws `SimFault` as `step` does, and for a state that is not a
// replay's (`ReplayRun::playing` false). After a tick that ends the replay (`replayIsOver`) the game is back at the results. `report` is the mixer's of the tick (`TickInput::soundReport`), which the
// end of the sound's stop-all flushes with.
void stepReplayHandler(SimState& state, const SimData& data, Events& events, ReplayRun& run, const SoundReport& report);

inline bool replayIsOver(const ReplayRun& run) { return run.player.phase == kReplayOver; }

}  // namespace kamata::sim
