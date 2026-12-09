#include "host/race_stage.h"

#include <cassert>
#include <cstdio>
#include <string_view>
#include <utility>

#include "core/contract.h"

namespace kamata::host {

RaceStage::RaceStage(PreparedRace race, RumbleSink* rumble, bool record, bool devWinKey) : race_(std::move(race)), devWinKey_(devWinKey && !race_.source.fromReplay()) {
  if (record) {
    recording_.emplace(race_.source, *race_.session);
    observers_.push_back(&*recording_);
  }
  if (rumble != nullptr) {
    motors_.emplace(*rumble);
    observers_.push_back(&*motors_);
  }
}

TickResult RaceStage::tick(const std::optional<ControlState>& live, std::optional<sim::PauseInput> pause, std::optional<core::LiveSoundSteps> steps) {
  if (closed_) core::contractViolation("RaceStage::tick on a stage that was closed: a race that is over is not stepped");
  joinTail();   // the last tick's tail reads the state and the sound this tick changes
  assert(tail_.idle());
  if (devWinKey_) {
    const bool pressed = live && live->devWin;
    if (pressed && !devKeyHeld_) pressDevWin();
    devKeyHeld_ = pressed;
  }
  TickResult result = stepTickCritical(*race_.session, race_.source, ticks_, live, race_.sound.get(), pause, steps);
  if (result.kind == TickKind::Stepped) {
    tail_.submit([this] { runTickTail(*race_.session, replay_, race_.sound.get()); });
    for (TickObserver* observer : observers_) observer->afterRaceTick(result);
    ++ticks_;
  }
  return result;
}

void RaceStage::useFfbSink(FfbSink* sink) {
  if (sink == nullptr || steeringForce_) return;
  steeringForce_.emplace(*sink);
  observers_.push_back(&*steeringForce_);
}

void RaceStage::pressDevWin() {
  if (const std::optional<std::string_view> refused = race_.session->devWin()) {
    std::printf("developer: F9 refused: %.*s\n", static_cast<int>(refused->size()), refused->data());
    return;
  }
  devWon_ = true;
  std::printf("developer: F9: the race is ended as a win in first place at tick %llu; it is not recorded\n", static_cast<unsigned long long>(ticks_));
}

TickResult RaceStage::startReplay(const std::optional<ControlState>& live) {
  if (!session().replayOffered()) return {.kind = TickKind::Refused, .message = "the replay is not offered for this race"};
  replayTicks_ = 0;
  return replayTick(live, true);
}

TickResult RaceStage::tickReplay(const std::optional<ControlState>& live) {
  if (!session().replayPlaying()) return {.kind = TickKind::Ended, .message = "the replay is not playing"};
  return replayTick(live, false);
}

// The tick's input is the source's (the live controls: the pad step reads Start and the view buttons from them), over the frame word that goes on from the race's own ticks. The sound is the race's:
// the driver's read-back goes in (never the source's stored reports, which are the race's ticks'), and the tick's sound events go to the driver, which writes the block to the output.
TickResult RaceStage::replayTick(const std::optional<ControlState>& live, bool start) {
  joinTail();   // the replay's tick changes the state and steps the sound the last race tick's tail may still be reading
  sim::TickInput input = race_.source.liveInput(ticks_ + replayTicks_, live);   // the live pads, whatever the race's own source
  if (race_.sound) {
    const SoundReadBack& readBack = race_.sound->readBack();
    input.soundReport = readBack.report;
    input.streamProgress = readBack.progress;
  }
  const bool fromResults = std::exchange(replayFromResults_, false);   // `askReplay`'s request, consumed (only a start reads it)
  const auto hashes = start ? race_.session->startReplay(input, fromResults) : race_.session->stepReplay(input);
  if (!hashes.ok()) return {.kind = TickKind::Refused, .message = hashes.error};
  if (race_.sound) race_.sound->step(race_.session->events());
  ++replayTicks_;
  return {.kind = TickKind::Stepped, .pads = input.pads};
}

bool RaceStage::mixSoundLane(std::vector<std::int16_t>* lane) {
  if (!race_.sound) return false;
  joinTail();
  race_.sound->mixIn(lane);
  return true;
}

void RaceStage::close() {
  if (closed_) {
    joinTail();   // (a second close still leaves nothing running)
    return;
  }
  closed_ = true;
  for (TickObserver* observer : observers_) observer->stopped();   // (the motors stop whatever the tail did)
  joinTail();   // the race is over: its last tick's tail is done, or its failure is thrown here
}

core::Outcome<std::vector<std::uint8_t>> RaceStage::recording() const {
  if (!recording_) return core::Outcome<std::vector<std::uint8_t>>::failure("the stage does not record its race");
  if (devWon_) return core::Outcome<std::vector<std::uint8_t>>::failure("the race was won with the developer's key: its pad samples would not replay it");
  return recording_->encode();
}

}  // namespace kamata::host
