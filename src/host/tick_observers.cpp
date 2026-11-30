#include "host/tick_observers.h"

namespace kamata::host {

RaceStart SessionRecorder::start() const {
  RaceStart start = source_.start();
  start.config = session_.setup().config;
  start.config.libraryRandom = session_.libraryRandomAtStart();
  return start;
}

void SessionRecorder::afterRaceTick(const TickResult& tick) {
  if (!recorder_) recorder_.emplace(start(), source_.setups());
  recorder_->add(tick.pads, tick.pause, tick.introEnded, tick.soundSteps);
}

core::Outcome<std::vector<std::uint8_t>> SessionRecorder::encode() const {
  return recorder_ ? recorder_->encode() : ReplayRecorder(start(), source_.setups()).encode();
}

}  // namespace kamata::host
