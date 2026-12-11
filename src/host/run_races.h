#pragma once
// The races of a windowed run, whichever shape the run has (live/live_run.cpp): the one race the loop steps itself (`--race`) or the player's races of a flow run (`PlayerStage`, which loads and replaces them). The run
// asks this class for the race in place, hands the first race to the player stage when the device is there, and ends the races once, saying what they recorded: one path for the two shapes, as the end of the run needs.
#include <cstdint>
#include <memory>
#include <string>

#include "core/clock.h"
#include "host/audio_ring.h"
#include "host/graphics_choice.h"
#include "host/music_word.h"
#include "host/options.h"
#include "host/player_races.h"
#include "host/player_stage.h"
#include "host/race_recordings.h"
#include "host/race_stage.h"
#include "host/rumble.h"
#include "host/scene_gpu.h"

namespace kamata::host {

// What the run's races did, at its end: the recordings (the files written, the explicit file's error, the last-race file's warnings), the ticks and replay hash of the race in place, and how many races were recorded when the
// run had several (`recordedRaces`; 0 for the loop's own race, whose recording is reported by its tick count).
struct RacesEnd {
  RecordingReport recorded;
  std::uint64_t ticks = 0;
  std::uint64_t replayHash = 0;
  unsigned recordedRaces = 0;
};

class RunRaces {
 public:
  // `first` is the race prepared at the start, in place; the recorder takes its scene and its builder before the run decides who steps it. A flow run has none (docs/status/k8/memory.md P2): its first race is
  // the first the player stage loads.
  RunRaces(std::unique_ptr<RaceStage> first, RaceRecordings recordings) : own_(std::move(first)), recordings_(std::move(recordings)) {}

  // The race in place: the first until the player stage replaces it; null in a flow run before its first race.
  RaceStage* inPlace() {
    if (players_) return players_->hasRace() ? &players_->stage() : nullptr;
    return own_.get();
  }

  // `--race`: the loop steps the first race itself. Its sound writes to `ring` (null: no device). Returns the race the loop steps.
  RaceStage& stepOwn(AudioRing* ring);

  // A flow run: the first race is the player stage's (`PlayerStage`'s arguments); the loop steps none, the screens do. Returns the races the screens see.
  PlayerRaces& handToPlayers(const RaceOptions& loadOptions, std::string disc, Vibration vibration, RumbleSink* rumble, AudioRing* ring, const core::Clock& clock, SceneGpu& gpu, bool holdLateLoad);

  // The wheel's force feedback for the race in place and the races the player stage loads from now on (`RaceStage::useFfbSink`).
  void useFfbSink(FfbSink* sink) {
    if (own_) own_->useFfbSink(sink);
    if (players_) players_->useFfbSink(sink);
  }

  // The game's one music word of the run (music_word.h): the composition root's, given to the player stage and to the pause (`FlowParts::music`).
  MusicWord& musicWord() { return music_; }

  // The player's extra chase camera for the races the player stage loads from now on (`PlayerStage::useExtraChaseCamera`); false before `handToPlayers` (the loop's own race keeps its start).
  bool useExtraChaseCamera(bool on) {
    if (!players_) return false;
    players_->useExtraChaseCamera(on);
    return true;
  }

  // The settings menu's graphics choice for the races the player stage loads from now on; false before `handToPlayers`.
  bool useGraphicsChoice(GraphicsChoice which, bool on) {
    if (!players_) return false;
    players_->useGraphicsChoice(which, on);
    return true;
  }

  // The race the loop steps (`stepOwn`), or none in a flow run.
  RaceStage* loopRace() { return players_ ? nullptr : own_.get(); }

  // The end of the run: the race in place is closed (the controller stops vibrating) and recorded, the player stage's races with it. Said once.
  RacesEnd finish();

 private:
  std::unique_ptr<RaceStage> own_;   // the first race, until the player stage takes it
  RaceRecordings recordings_;
  MusicWord music_;                    // before the player stage that holds a reference to it
  std::unique_ptr<PlayerStage> players_;
};

}  // namespace kamata::host
