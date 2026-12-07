#include "host/replay_recorder.h"

#include <utility>

#include "core/maths_fingerprint.h"
#include "core/replay.h"
#include "sim/pad_setup.h"

namespace kamata::host {

namespace {
constexpr const char* kBuildId = "kamata host recorder";   // the file says what wrote it; the GPU and the driver are informational and the host's recorder has none
}

ReplayRecorder::ReplayRecorder(const RaceStart& start, const sim::PadSetups& setups) : start_(start), setups_(setups) { start_.introTicks = 0; }

void ReplayRecorder::add(const sim::PadSamples& pads, sim::PauseInput pause, bool introEnded, std::optional<core::LiveSoundSteps> steps) {
  const core::LiveSoundSteps before = steps_.empty() ? start_.soundSteps : steps_.back();
  steps_.push_back(steps ? *steps : before);
  if (steps_.back() != before) stepsChanged_ = true;
  inputs_.push_back(sim::encodePauseInput(pause));   // the tick's own record: the pause choice and the menu's music word it carries (the steps are put in front of the pad records at `encode`)
  const std::size_t at = inputs_.size();
  inputs_.resize(at + sim::kPadCount * sim::kPadSampleBytes);
  for (std::size_t p = 0; p < pads.size(); ++p)
    sim::encodePadSample(pads[p], std::span<std::uint8_t, sim::kPadSampleBytes>(inputs_.data() + at + p * sim::kPadSampleBytes, sim::kPadSampleBytes));
  ++ticks_;
  if (introEnded && !introEnded_) {
    introEnded_ = true;
    start_.introTicks = static_cast<std::uint32_t>(ticks_);   // the countdown starts with the record after the tick whose clock ended the flyover: the tick's index plus one
  }
}

core::Outcome<std::vector<std::uint8_t>> ReplayRecorder::encode() const {
  core::Replay replay;
  replay.header.seed = start_.seed;
  replay.header.maths_hash = core::mathsFingerprint();
  replay.header.port_count = static_cast<std::uint8_t>(sim::kPadCount);
  replay.header.record_size = static_cast<std::uint16_t>(sim::kPadSampleBytes);
  replay.header.tick_record_size = 1;   // the pause choice of each tick
  replay.header.build_id = kBuildId;
  replay.header.race_start = encodeRaceStart(start_);
  replay.header.controls = sim::padSetupsToRecords(setups_);
  replay.inputs = inputs_;
  if (stepsChanged_) {   // the volumes changed in the race: each tick's record holds the steps in force after the pause byte (version 4)
    constexpr std::size_t kTick = 1 + sim::kPadCount * sim::kPadSampleBytes;
    replay.inputs.clear();
    for (std::size_t t = 0; t < steps_.size(); ++t) {
      replay.inputs.push_back(inputs_[t * kTick]);
      replay.inputs.insert(replay.inputs.end(), steps_[t].begin(), steps_[t].end());
      replay.inputs.insert(replay.inputs.end(), inputs_.begin() + static_cast<std::ptrdiff_t>(t * kTick + 1), inputs_.begin() + static_cast<std::ptrdiff_t>((t + 1) * kTick));
    }
    replay.header.tick_record_size = 4;
  }
  if (stepsChanged_ || start_.soundSteps != core::kDefaultSoundSteps) replay.header.version = core::kReplayVersionSteps;   // a race at the default volumes is a version 3 file, byte for byte
  if (start_.extraChaseCamera) replay.header.version = core::kReplayVersionCamera;   // the start block's 72nd word (a race without the extra chase camera is the file it was)
  return core::encodeReplay(replay);
}

}  // namespace kamata::host
