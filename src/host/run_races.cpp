#include "host/run_races.h"

#include <utility>

namespace kamata::host {

RaceStage& RunRaces::stepOwn(AudioRing* ring) {
  if (ring != nullptr && own_->sound() != nullptr) own_->sound()->borrowOutput(*ring);
  return *own_;
}

PlayerRaces& RunRaces::handToPlayers(const RaceOptions& loadOptions, std::string disc, Vibration vibration, RumbleSink* rumble, AudioRing* ring, const core::Clock& clock, SceneGpu& gpu, bool holdLateLoad) {
  players_ = std::make_unique<PlayerStage>(std::move(own_), music_, loadOptions, std::move(disc), vibration, rumble, ring, recordings_, clock, gpu, holdLateLoad);
  return *players_;
}

RacesEnd RunRaces::finish() {
  RacesEnd end;
  if (players_) {
    players_->close();
    end.recorded = players_->report();
    end.recordedRaces = players_->recordedRaces();
  } else if (own_ && own_->recordedTicks() > 0) {
    end.recorded = writeRecording(recordings_, 1, own_->recording());
  }
  if (RaceStage* race = inPlace()) {
    end.ticks = race->ticks();
    end.replayHash = race->replay().value();
  }
  return end;
}

}  // namespace kamata::host
