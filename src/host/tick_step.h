#pragma once
// One tick of a race as the host steps it, the same for the headless run and the windowed one: the source's input for the tick, the session's step, and the tick's two hashes
// chained into the replay hash. One definition, so the claim that both runs make the same chain is true by construction.
#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "host/hash_chain.h"
#include "host/race_session.h"
#include "host/race_sound.h"
#include "host/race_source.h"
#include "host/rumble.h"
#include "host/wheel_ffb.h"
#include "sim/pad_sample.h"
#include "sim/race_pause_stage.h"

namespace kamata::host {

enum class TickKind : std::uint8_t {
  Stepped,    // the tick ran and its hashes are in the chain
  Refused,    // the simulation or the adapter refused it: the race is over (`message` says why)
  BadInput,   // the source could not give the tick's input (a replay record that is not a sample): an error, not a refusal
  Ended,      // the race had already ended (`outcome` says how): nothing was stepped, and it is an end, not a refusal
};

struct TickResult {
  TickKind kind = TickKind::Stepped;
  std::string message;
  sim::RaceOutcome outcome = sim::RaceOutcome::Running;   // with `Ended`: how the race ended
  sim::PadSamples pads;       // the pad samples the tick consumed, whatever the source (a replay's records, the controllers'): what a recording of the run holds
  RumbleLevels rumble;        // what the first player's pad record asks of the motors after the tick (`rumbleOf`); none in a paused tick: the controller is quiet from the first one
  FfbState ffb;               // the player's car for the wheel's torque model (presentation only: never hashed or recorded); inactive in a paused tick
  sim::PauseInput pause = sim::PauseChoice::None;   // the pause choice the tick was given (what a recording of the run writes: the replay format's per-tick pause byte, `ReplayRecorder::add`)
  std::optional<core::LiveSoundSteps> soundSteps;   // the options' volume steps the tick put in force (the pause's sound page, or a replay's record), none when it changed nothing: what a recording writes beside the pause byte
  bool paused = false;        // the race was paused after the tick (`sim::raceIsPaused`)
  bool introEnded = false;    // the tick's clock ended the race-start flyover: the countdown starts with the next tick (what a recording says as its start block's `introTicks`)
};

// Whether the replay's number (`RaceStart::introTicks`: the record at which its race starts the countdown, 0 for none) disagrees with the simulation's at tick `tick`, whose clock did or did not
// end the flyover (`ended`): the message with both numbers, or nothing. A replay shorter than its declared record is never asked: only the ticks it has are checked.
std::optional<std::string> introEndMismatch(std::uint32_t declared, bool ended, std::uint64_t tick);

// The pause choice tick `tick` is stepped with: the source's final one when it records choices (a replay with a tick record: used as it is, a recorded None included), else the host's own rule over
// the pads while it has no menu (`sim::pauseChoiceFromPads`, with the pad records as they stand before the tick's pad step and the tick's samples).
sim::PauseInput pauseChoiceOfTick(const RaceSource& source, std::uint64_t tick, const sim::Race& race, const std::array<sim::Pad, sim::kPadCount>& pads, const sim::PadSamples& samples);

// What tick `tick` reads of the sound, as one decision (docs/behaviour/audio-host.md 2.2 and 6.1): the report the source brings (a V4 run's, from the oracle's trace) with no stream progress (a source
// that brings the driver's reply brings all of it, D654), else what `sound` last said of the voices and the streams, else the default (every voice silent, no progress).
SoundReadBack soundReadBackFor(const RaceSource& source, std::uint64_t tick, const RaceSound* sound);

// A race that has ended (`RaceSession::outcome`) is not stepped: the result is `Ended`. While the race is paused the tick's `TickInput::pause` is `pause`, the pause menu's choice for the tick (`GamePause`), when it is given;
// else the source's final choice when it records one (a replay with a tick record: used as it is, a recorded None included), else `sim::pauseChoiceFromPads` of the tick's sample (a new Start press while paused is Resume: the
// callers with no menu, `--race` over a file with no tick record, the tools), so a replay of the samples reproduces a pause.
// Steps tick `tick` of `source` on `session` (with `live`'s controls in the default race, `RaceSource::input`) and, when it ran, adds its state hash and events hash to `replay`.
// For a replay the simulation's end of the flyover is checked against the start block (`introEndMismatch`): a mismatch is `BadInput`, with both numbers (D466).
// The tick's `TickInput::soundReport` and `streamProgress` are `soundReadBackFor`'s; after an accepted tick `sound` renders the tick's block (docs/behaviour/audio-host.md 6.1), after a refused one it does not. Its hash is its own and never joins `replay`.
// `steps`: the options' volume steps the menu gives the tick (the pause's resume, after its sound page), else the source's record; steps other than the ones in force are applied before the tick steps (`RaceSession::useSoundSteps`) and are the result's `soundSteps`.
// `stepTick` is `stepTickCritical` and, when that ran the tick (`TickKind::Stepped`), `runTickTail`. A host that wants the tail off its thread (`RaceStage`, K10 deck pacing) calls the two parts itself.
TickResult stepTick(RaceSession& session, const RaceSource& source, std::uint64_t tick, HashChain& replay, std::optional<ControlState> live, RaceSound* sound = nullptr,
                    std::optional<sim::PauseInput> pause = std::nullopt, std::optional<core::LiveSoundSteps> steps = std::nullopt);

// The part of `stepTick` the next picture depends on: the input, the volumes, the simulation's step and the view facts, the intro check and the result (the pads, the rumble levels, the pause state). It never touches
// `sound` beyond reading its read-back (`const`), and adds nothing to the chain.
TickResult stepTickCritical(RaceSession& session, const RaceSource& source, std::uint64_t tick, std::optional<ControlState> live, const RaceSound* sound = nullptr,
                            std::optional<sim::PauseInput> pause = std::nullopt, std::optional<core::LiveSoundSteps> steps = std::nullopt);

// What a tick that ran leaves for later (it reads the session's state and events and changes nothing in it, so it may run beside the picture's work; the next tick, and anything else that touches the session's
// state, `sound` or `replay`, must wait for it): `sound` renders the tick's block (its hash and the ring are its own), then the state hash and the events hash of the tick join `replay`, in that order, as before.
void runTickTail(const RaceSession& session, HashChain& replay, RaceSound* sound);

}  // namespace kamata::host
