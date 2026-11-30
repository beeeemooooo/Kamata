#pragma once
// The headless run of a race (docs/behaviour/host-race.md 2): every tick of a source stepped through the session, the frame of each built, and what that gave summed up: the
// chained hashes (the replay hash, the view's facts, the frontend's command streams) and the time spent. No window, no device and no output of its own.
#include <cstdint>
#include <optional>
#include <string>

#include "core/clock.h"
#include "core/outcome.h"
#include "host/frame_builder.h"
#include "host/race_session.h"
#include "host/race_sound.h"
#include "host/race_source.h"

namespace kamata::host {

struct HeadlessReport {
  std::uint64_t ticks = 0;            // the ticks that completed
  std::uint64_t replayHash = 0;       // the state's hash and the events' hash of each tick, chained from the FNV offset (the K1 free run's kind of number)
  std::uint64_t factsHash = 0;        // `view::hashViewFacts` of each tick, chained
  std::optional<std::uint64_t> audioHash;   // `audio::OutputHashChain` over each tick's block (none when the run was given no sound)
  std::uint64_t streamHash = 0;       // `render::hashCommandStream` of each built frame, chained
  std::uint32_t frames = 0;           // the frames built (a tick with no camera builds none)
  std::uint32_t framesSkipped = 0;
  core::Nanoseconds simulationTime = 0;   // in the session's step (the simulation and the view adapter)
  core::Nanoseconds frameTime = 0;        // in the frame builder
  sim::RaceOutcome outcome = sim::RaceOutcome::Running;   // how the race ended when it did (a finish, the time limit): the run stops there, which is not a refusal
  std::string refusal;                // empty, or why the race ended early: the simulation or the adapter refused a tick
};

// Runs up to `maxTicks` ticks of `source`. Fails (an error, not a refusal) for an input that does not read or a frame the frontend refuses; a refused tick ends the run with the
// report so far and `refusal` set. The difference is meant: a tick the simulation or the adapter refuses is a race that cannot go on (reported), a frame the hash refuses is a broken
// adapter contract (`view::hashFrameFacts`), an error with no report.
core::Outcome<HeadlessReport> runHeadless(RaceSession& session, FrameBuilder& frames, const RaceSource& source, std::uint64_t maxTicks, const core::Clock& clock, RaceSound* sound = nullptr);

}  // namespace kamata::host
