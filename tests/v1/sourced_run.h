#pragma once
// The race run from its sources (K3 S2, docs/behaviour/pads.md 7): a state made by `sim::setup` over the data, the race's configuration and the seed, then
// `sim::stepRaceTick` fed only with what a host gives (the pad samples, the frame word, the end of the intro) and with the tint (the one `External` word the test
// layer stands in for: the car's colour values, written by the draw side's light blend, S4's) and the other draw-side words the tree reads (`standInsFrom`).
// Nothing else is taken from a recording: no other `External` field is copied.
// `v1_free_run --sourced` runs it beside the recording-fed free run and reports, per field, the first tick the two differ (K3 S2: each difference is a stand-in or
// a writer outside the simulation, listed in docs/behaviour/pads.md 7). Test tool.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "sim/race_config.h"
#include "sim/race_run.h"
#include "sim/setup.h"
#include "sim_data_load.h"

namespace kamata::v1 {

// The words the tree reads that the draw side writes (docs/behaviour/pads.md 7: ledger/draw-writers.tsv): the cars' colour values (`22AC88`, car +0x460), the
// lamp table's index of each player record (registered at 0x22C730; the set-up writes it from the car's class since D1090, and the recording's value is the same) and the listener's flag and node (the
// players' second records; written by the view stage after the tick, `sim::storeListenerSpot`, D446: a run that steps only the tree takes them from the recording). The cars' sound
// records' first bytes are not stood in for any more: the set-up writes them from the loader's data (D690).
// Until S4 ports the others' writers they come from the recording, in the test layer only.
inline void standInsFrom(sim::SimState& to, const sim::SimState& recorded) {
  for (std::size_t i = 0; i < to.cars.size(); ++i)
    for (std::size_t k = 0; k < 3; ++k) to.cars[i].tint[k] = recorded.cars[i].tint[k];
  for (std::size_t i = 0; i < to.status.size(); ++i) to.status[i].index = recorded.status[i].index;
  for (std::size_t i = 0; i < to.playerSeconds.size(); ++i) {
    to.playerSeconds[i].listenerNode = recorded.playerSeconds[i].listenerNode;
    to.playerSeconds[i].listenerSet = recorded.playerSeconds[i].listenerSet;
  }
}

// The cars' sound's input of a tick from the recording, for a race seen from the driver's view (the camera's modes 1 and up are not ported): the listener the camera stores at the end of
// the tick before is the viewed car's place and velocity with the car's own angles (the camera's are the car's negated and the listener's the camera's negated: view.md 5), which
// the player's sound record holds at the call (the tree's snapshot, 0x216920); the camera's mode and focal length are constant in a race (the caller reads them once).
inline sim::CarSoundInput carSoundInputFrom(const sim::SimState& recorded, bool chaseCamera, float focalLength) {
  const sim::PlayerSoundRecord& viewed = recorded.playerSounds[0];
  sim::CarSoundInput input;
  input.listener = {viewed.position, viewed.angles, viewed.velocity};
  input.chaseCamera = chaseCamera;
  input.focalLength = focalLength;
  return input;
}

// What the run from sources is not expected to have in common with the recording-fed run, field by field (the label is the walker's, "car 3"; docs/behaviour/pads.md 7):
// the sound's records (no sound in K3a: no table of sounds, the allocator, handles, queue and channel are not made), the cars' `sparkWait` (the sparks' bursts draw from the C
// library's generator, which the sound's voice starts also draw from; the sparks themselves are no longer state, D451), the second records' restart byte (written by the sound's
// code from a contact flag the recording had at its first tick), the word the intro camera and the results code write (`modeWait`, K5 and K6) and the demo handler's count (`playbackCount`, K5).
inline bool sourcedSkips(std::string_view label, std::string_view field) {
  if (label.rfind("sound ", 0) == 0) return true;
  if (label.rfind("player second record", 0) == 0 && field == "restart") return true;
  if (label.rfind("car ", 0) == 0 && field == "sparkWait") return true;
  if (label == "race" && (field == "modeWait" || field == "playbackCount")) return true;
  if (label == "unmapped") return field == "libraryRandom" || field == "facts.trailLevels" || field == "sound.handles" || field == "sound.course";
  return false;
}

// The hash of what a tick handed out, without the sound requests (a run with no sound makes none).
inline std::uint64_t eventsHashWithoutSound(sim::Events events) {
  events.sound.clear();
  return sim::eventsHash(events);
}

class SourcedRun {
 public:
  // `entry` is the recording's first call: the race starts from `setup`, then one tick runs (the recording's first call is the second tick of the race: the first-tick check,
  // setup-and-seed.md 12.6), fed with `first` and the stand-ins of `entry`. `noSound` runs with no table of sounds (`SoundData::hasTable`).
  void start(const sim::SimData& data, const sim::RaceConfig& config, std::uint16_t seed, const sim::PadSetups& setups, const sim::TickInput& first, const sim::CarSoundInput& firstListener,
             const sim::SimState& entry, bool noSound) {
    data_ = std::make_unique<sim::SimData>(data);
    if (noSound) data_->sound.enabled = false;
    setups_ = setups;
    state_ = std::make_unique<sim::SimState>();
    sim::Events setupEvents;
    sim::setup(*state_, *data_, config, seed, setupEvents);
    countStreamEvents(setupEvents, 0);  // the music's stop and start the set-up asks of the driver (tick 0)
    runTick(first, firstListener, entry);
  }

  // One tick: the draw-side words are the recording's of the call, the rest is the host's `input`.
  void step(const sim::TickInput& input, const sim::CarSoundInput& listener, const sim::SimState& recorded) { runTick(input, listener, recorded); }

  const sim::SimState& state() const { return *state_; }
  const sim::Events& events() const { return events_; }
  std::uint32_t ticks() const { return ticks_; }  // the ticks the run has made: the set-up is tick 0 (its events), the first tick after it 1
  // The streamed channels' events the run made (the set-up's at tick 0), by kind, and the first few as "tick kind entry".
  const std::map<std::string, unsigned>& streamEventCounts() const { return streamCounts_; }
  const std::vector<std::string>& streamEventLog() const { return streamLog_; }

 private:
  void runTick(const sim::TickInput& input, const sim::CarSoundInput& listener, const sim::SimState& recorded) {
    standInsFrom(*state_, recorded);
    events_.clear();
    sim::stepRaceTick(*state_, *data_, setups_, input, listener, events_);
    countStreamEvents(events_, ++ticks_);
  }

  struct StreamName {
    std::string name;
    std::string detail;
  };
  static StreamName nameOf(const sim::SoundEvent& event) {
    if (const auto* e = std::get_if<sim::StreamDiscStart>(&event)) return {"disc start", "entry " + std::to_string(e->entry) + (e->running ? " running" : " paused")};
    if (std::holds_alternative<sim::StreamDiscRun>(event)) return {"disc run", ""};
    if (std::holds_alternative<sim::StreamDiscStop>(event)) return {"disc stop", ""};
    if (const auto* e = std::get_if<sim::StreamDiscPair>(&event)) return {"disc pair", std::to_string(e->pair)};
    if (const auto* e = std::get_if<sim::StreamClip>(&event)) return {"clip", "slot " + std::to_string(e->slot)};
    if (std::holds_alternative<sim::StreamStop>(event)) return {"clip stop", ""};
    if (std::holds_alternative<sim::StreamMemoryClip>(event)) return {"memory clip", ""};
    return {};
  }
  static constexpr std::size_t kStreamLogLines = 24;   // the lines of the log a run prints: the first stream events are the ones read
  void countStreamEvents(const sim::Events& events, std::uint32_t tick) {
    for (const sim::SoundEvent& event : events.sound) {
      const StreamName n = nameOf(event);
      if (n.name.empty()) continue;
      ++streamCounts_[n.name];
      if (streamLog_.size() < kStreamLogLines) streamLog_.push_back(std::to_string(tick) + " " + n.name + (n.detail.empty() ? "" : " " + n.detail));
    }
  }

  std::unique_ptr<sim::SimData> data_;
  std::unique_ptr<sim::SimState> state_;
  sim::PadSetups setups_{};
  sim::Events events_;
  std::map<std::string, unsigned> streamCounts_;
  std::vector<std::string> streamLog_;
  std::uint32_t ticks_ = 0;
};

}  // namespace kamata::v1
