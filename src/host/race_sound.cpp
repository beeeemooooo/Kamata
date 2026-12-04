#include "host/race_sound.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "core/hash.h"

namespace kamata::host {

namespace {

// "name N, " for a count that is not zero.
void addCount(std::string& out, const char* name, std::uint64_t value) {
  if (value != 0) out += std::string(name) + " " + std::to_string(value) + ", ";
}

std::string notHandled(const SoundAdapterCounts& c) {
  std::string out;
  addCount(out, "memory clips", c.memoryClips);
  addCount(out, "pair changes of a playing music", c.pairWhilePlaying);
  addCount(out, "bad stream slot", c.badStream);
  addCount(out, "bad voice", c.badVoice);
  addCount(out, "bad half", c.badHalf);
  addCount(out, "sample or envelope for a playing voice", c.unusedFields);
  addCount(out, "start without its fields", c.startWithoutFields);
  return out;
}

std::string ignoredBy(const IgnoredCommands& i) {
  std::string out;
  addCount(out, "bad voice", i.badVoice);
  addCount(out, "missing sample", i.missingSample);
  addCount(out, "bad half", i.badHalf);
  addCount(out, "unknown preset", i.unknownPreset);
  addCount(out, "bad stream", i.badStream);
  addCount(out, "missing stream", i.missingStream);
  addCount(out, "stream failed", i.streamFailed);
  return out;
}

// The commands the mixer was given, by kind, and what sounded: a line that says whether a run made sound at all.
std::string commandsLine(const EngineCounts& c) {
  return "commands: " + std::to_string(c.startVoice) + " voice starts, " + std::to_string(c.changeVoice) + " changes, " + std::to_string(c.releaseVoice) + " releases, " + std::to_string(c.stopVoice) +
         " stops, " + std::to_string(c.master) + " master, " + std::to_string(c.voiceReverb) + " voice reverbs, " + std::to_string(c.reverb) + " reverbs, " + std::to_string(c.startStream) +
         " stream starts, " + std::to_string(c.stopStream) + " stream stops, " + std::to_string(c.streamLevel) + " stream levels; up to " + std::to_string(c.mostVoices) +
         " voices at once, a stream playing in " + std::to_string(c.blocksWithStream) + " blocks";
}

}  // namespace

RaceSound::RaceSound(SoundAssets assets) : engine_(std::move(assets)) {}

void RaceSound::step(const sim::Events& events) {
  if (starts_ != nullptr) {
    for (const sim::SoundEvent& event : events.sound) {
      const auto* change = std::get_if<sim::VoiceChange>(&event);
      if (change != nullptr && change->fields.sample) starts_->push_back({engine_.ticks(), change->voice, change->left, change->right, change->sample.bank, change->sample.sample});
    }
  }
  const std::span<const audio::Command> commands = adapter_.translate(events.sound);
  const std::span<const std::int16_t> block = engine_.renderTick(commands);
  if (capture_ != nullptr) capture_->insert(capture_->end(), block.begin(), block.end());
  if (lane_ != nullptr && !lane_->empty()) {   // K8 F1: the lane joins the ring's copy only (D1886)
    mixed_.assign(block.begin(), block.end());
    const std::size_t n = std::min(mixed_.size(), lane_->size());
    for (std::size_t i = 0; i < n; ++i) mixed_[i] = static_cast<std::int16_t>(std::clamp<std::int32_t>(std::int32_t{mixed_[i]} + (*lane_)[i], -32768, 32767));
    lane_->clear();
    if (out_ != nullptr) out_->write(mixed_);
  } else if (out_ != nullptr) {
    out_->write(block);   // a block the ring has no room for is dropped and counted by the ring
  }
  readBack_ = adapter_.readBack(engine_.voiceStates(), engine_.streamStates());
}

void RaceSound::stopAll() {
  engine_.silence();
  readBack_ = adapter_.readBack(engine_.voiceStates(), engine_.streamStates());
}

void RaceSound::restart() {
  engine_.silence();
  adapter_.restart();
  readBack_ = SoundReadBack{};   // what a sound just made answers before its first block
}

std::string RaceSound::summary() const {
  std::string text = "sound: " + std::to_string(engine_.ticks()) + " ticks, audio hash " + core::toHex16(engine_.hash());
  text += std::string(1, '\n') + commandsLine(engine_.counts());
  if (const std::string n = notHandled(adapter_.counts()); !n.empty()) text += "; not handled: " + n.substr(0, n.size() - 2);
  if (const std::string i = ignoredBy(engine_.ignored()); !i.empty()) text += "; mixer ignored: " + i.substr(0, i.size() - 2);
  if (engine_.ignored().streamFailed > 0) text += "; a music read from the disc failed: the slot ended, so the stream's progress the simulation read changed and this run is not reproducible";
  if (out_ != nullptr) text += "; device: " + std::to_string(out_->underruns()) + " underruns, " + std::to_string(out_->overruns()) + " overruns";
  return text;
}

}  // namespace kamata::host
