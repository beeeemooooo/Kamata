#include "host/flow_music.h"

#include <utility>

#include "sim/sim_data.h"
#include "sim/sound_flush.h"
#include "sim/sound_levels.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_stream_flow.h"

namespace kamata::host {

namespace {

// The music's voices: 47 plays the left channel and 46 the right (sound_stream_flow.h `updateMusicLevels`).
constexpr std::int32_t kLeftVoice = sim::kStreamFirstVoice, kRightVoice = sim::kStreamFirstVoice - 1;
// The id's index in the options' table of levels: `trackLevels[id - 1]` for an id below 0x18.
constexpr std::size_t kCinematicTrackLevel = 0;

sim::VoiceChange levelChange(std::int32_t voice, bool leftSide, std::int16_t level) {
  sim::VoiceChange change{};
  change.voice = voice;
  (leftSide ? change.fields.left : change.fields.right) = true;
  (leftSide ? change.left : change.right) = level;
  return change;
}

// The voices' levels for a given level: the voice's levels (`0x294038`, given pan, locked, the ramp's level, the stereo word).
MusicLevels levelsOf(std::uint16_t given, std::uint16_t ramp, bool stereo) {
  const auto work = [&](std::uint16_t first, std::uint16_t second) {
    sim::VoiceLevelInputs in{};
    in.panMode = sim::kPanGiven;
    in.givenLeft = first;
    in.givenRight = second;
    in.locked = true;   // the music's voices are locked (the stream's set-up)
    in.rampLevel = ramp;
    in.stereo = stereo;
    return sim::voiceLevels(in, [](std::uint32_t) -> std::uint16_t { return 0; });   // a given pan reads no table
  };
  MusicLevels out;
  out.left = work(given, 0).left;
  out.right = work(0, given).right;
  return out;
}

const char* nameOf(MusicCue cue) {
  switch (cue) {
    case MusicCue::Prepare: return "prepare";
    case MusicCue::Start: return "start";
    case MusicCue::Stop: return "stop";
  }
  return "?";
}

}  // namespace

SoundWants flowMusicWants() {
  SoundWants wants;
  wants.streams.push_back(kCinematicMusicEntry);
  return wants;
}

MusicLevels cinematicMusicLevels(const sim::SoundData& data) {
  const std::int32_t word = data.streamOptions.trackLevels[kCinematicTrackLevel];
  const std::uint16_t scaled = static_cast<std::uint16_t>((word << 14) >> 16);   // `0x2A1010`
  const std::uint16_t ramp = sim::rampLevel(data.rampLevels, sim::kMusicRampDefault);
  MusicLevels levels = levelsOf(scaled, ramp, data.stereo != 0);
  levels.target = scaled;
  levels.ramp = ramp;
  levels.stereo = data.stereo != 0;
  return levels;
}

FlowMusic::FlowMusic(SoundAssets assets, MusicLevels levels) : sound_(std::move(assets)), levels_(levels) {}

void FlowMusic::cue(MusicCue cue) {
  marks_.push_back({sound_.ticks(), cue});
  switch (cue) {
    case MusicCue::Prepare:   // paused, the voices at 0 (the stream's set-up) with the target the call sets
      pending_.sound.push_back(sim::StreamDiscStart{kCinematicMusicEntry, kCinematicMusicChannels, false});
      giveLevels(0, 0);
      given_ = 0;
      break;
    case MusicCue::Start:
      pending_.sound.push_back(sim::StreamDiscRun{});
      running_ = true;
      break;
    case MusicCue::Stop:
      pending_.sound.push_back(sim::StreamDiscStop{});
      running_ = false;
      break;
  }
}

void FlowMusic::giveLevels(std::int16_t left, std::int16_t right) {
  pending_.sound.push_back(levelChange(kLeftVoice, true, left));
  pending_.sound.push_back(levelChange(kRightVoice, false, right));
  words_.push_back({sound_.ticks(), kLeftVoice, left});
  words_.push_back({sound_.ticks(), kRightVoice, right});
}

void FlowMusic::step() {
  if (running_ && given_ != levels_.target) {   // the flush moves the given level toward the target, one step a tick, from the tick after the go (0x294230)
    given_ = sim::followedGivenLevels({given_, given_}, {levels_.target, levels_.target}, false).left;
    const MusicLevels now = levelsOf(given_, levels_.ramp, levels_.stereo);
    giveLevels(now.left, now.right);
  }
  sound_.step(pending_);
  pending_.clear();
}

std::string FlowMusic::summary() const {
  std::string text = "flow sound:";
  for (const MusicMark& mark : marks_) text += " " + std::string(nameOf(mark.cue)) + " at tick " + std::to_string(mark.tick) + ";";
  if (marks_.empty()) text += " no music event;";
  text += "\n" + sound_.summary();
  return text;
}

}  // namespace kamata::host
