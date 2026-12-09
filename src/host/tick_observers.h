#pragma once
// The two observers of a race tick (`tick_observer.h`): the one that records the run as a replay (docs/behaviour/host-race.md 4d) and the one that carries the tick's motor levels to the controller.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/outcome.h"
#include "host/race_session.h"
#include "host/race_source.h"
#include "host/replay_recorder.h"
#include "host/rumble.h"
#include "host/tick_observer.h"
#include "host/wheel_ffb.h"

namespace kamata::host {

// Records the pad samples the race's ticks consume. It takes the start words at the first tick, so after whatever the lead-in did to the session before it (the hand-over of the library's random
// state): the source's start block with the set-up's `config` and the random state the race began from (`RaceSession::libraryRandomAtStart`). The one place that makes a recorder's start.
class SessionRecorder final : public TickObserver {
 public:
  SessionRecorder(const RaceSource& source, const RaceSession& session) : source_(source), session_(session) {}
  void afterRaceTick(const TickResult& tick) override;
  void stopped() override {}
  std::size_t ticks() const { return recorder_ ? recorder_->ticks() : 0; }
  // The file's bytes for the ticks so far (a header with no ticks when none ran).
  core::Outcome<std::vector<std::uint8_t>> encode() const;

 private:
  RaceStart start() const;
  const RaceSource& source_;
  const RaceSession& session_;
  std::optional<ReplayRecorder> recorder_;
};

// Hands each tick's motor levels to the controller, and none when the loop stops.
class RumbleObserver final : public TickObserver {
 public:
  explicit RumbleObserver(RumbleSink& sink) : sink_(sink) {}
  void afterRaceTick(const TickResult& tick) override { sink_.set(tick.rumble); }
  void stopped() override { sink_.set({}); }

 private:
  RumbleSink& sink_;
};

// Hands each tick's car snapshot to the wheel's backend, and an inactive one when the loop stops (the wheel goes to
// rest at a pause, a menu, a lost focus and the race's end: the snapshot says the pause, the sink's owner says the rest).
class FfbObserver final : public TickObserver {
 public:
  explicit FfbObserver(FfbSink& sink) : sink_(sink) {}
  void afterRaceTick(const TickResult& tick) override { sink_.set(tick.ffb); }
  void stopped() override { sink_.set({}); }

 private:
  FfbSink& sink_;
};

}  // namespace kamata::host
