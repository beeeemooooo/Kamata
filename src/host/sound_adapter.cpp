#include "host/sound_adapter.h"

#include <array>
#include <optional>
#include <type_traits>
#include <variant>
#include <vector>

#include "host/sound_streams.h"
#include "sim/sound_master.h"
#include "sim/sound_voice.h"

namespace kamata::host {

namespace {

static_assert(static_cast<std::int32_t>(audio::kVoiceCount) == sim::kVoiceCount, "the mixer and the game's allocator have the same voices");
static_assert(sim::SoundReport{}.voices.size() == audio::kVoiceCount);

// What the adapter remembers of a voice between ticks: the values the game has sent it (a start takes them all, a change sends only some), the reverb flag, and whether it is keyed on.
struct VoiceMemory {
  core::SampleRef sample{0, 0};
  std::int16_t left = 0, right = 0;
  std::uint16_t note = 0, baseNote = 0;   // the high byte is the note number, the low byte a fine tune in 1/128 semitone
  core::SoundEnvelope envelope;
  bool reverb = false;
  bool keyedOn = false;                   // keyed on and not released: the key the read-back reports (the driver's key status)
  sim::VoiceFields seen;                  // which of the seven fields of a start have ever been sent
};

struct ReverbMemory {
  std::int16_t depthLeft = 0, depthRight = 0;
};

struct State {
  std::array<VoiceMemory, audio::kVoiceCount> voices{};
  std::array<ReverbMemory, audio::kHalfCount> reverbs{};
  SoundStreams streams;
  std::int16_t masterLeft = audio::kFullLevel, masterRight = audio::kFullLevel;
  SoundAdapterCounts counts;   // the streams count their own (`SoundStreams::counts`); `SoundAdapter::counts` joins them
};

bool allSeen(const sim::VoiceFields& f) { return f.left && f.right && f.note && f.baseNote && f.sample && f.attackDecay && f.sustainRelease; }

// The master volume's field bits as `sim::MasterVolume::fields` has them.
constexpr std::uint32_t kMasterLeft = 1, kMasterRight = 2;

// A note as the game sends it as the mixer's pitch: the high byte the note, the low byte a fine tune in 1/128 semitone (it spans two; the driver adds it to the tone's own and carries
// into the note), the mixer's own unit, so the word's two bytes pass as they are (audio-host.md 1.4).
audio::Pitch noteOf(std::uint16_t note, std::uint16_t baseNote) {
  return audio::PitchNote{static_cast<std::uint8_t>(note >> 8), static_cast<std::uint8_t>(note & 0xFF), static_cast<std::uint8_t>(baseNote >> 8), static_cast<std::uint8_t>(baseNote & 0xFF)};
}

class Translator {
 public:
  Translator(State& state, std::span<const sim::SoundEvent> events, std::vector<audio::Command>& out) : state_(state), events_(events), out_(out) {
    lastOn_.fill(-1);
    for (std::size_t i = 0; i < events.size(); ++i)
      if (const auto* key = std::get_if<sim::VoiceKey>(&events[i]); key != nullptr && key->on && voiceOk(key->voice)) lastOn_[static_cast<std::size_t>(key->voice)] = static_cast<int>(i);
  }

  void run() {
    state_.streams.beginTick(out_);
    for (std::size_t i = 0; i < events_.size(); ++i) {
      index_ = static_cast<int>(i);
      std::visit([this](const auto& event) { apply(event); }, events_[i]);
    }
  }

 private:
  static bool voiceOk(std::int32_t voice) { return voice >= 0 && voice < sim::kVoiceCount; }
  static bool halfOk(std::int32_t half) { return half >= 0 && half < static_cast<std::int32_t>(audio::kHalfCount); }

  void apply(const sim::VoiceChange& change) {
    if (!voiceOk(change.voice)) {
      ++state_.counts.badVoice;
      return;
    }
    if (SoundStreams::isStreamVoice(change.voice)) {   // a stream's level, not a sample voice's change
      state_.streams.apply(change, out_);
      return;
    }
    const auto voice = static_cast<std::uint32_t>(change.voice);
    VoiceMemory& memory = state_.voices[voice];
    const sim::VoiceFields& f = change.fields;
    if (f.left) memory.left = change.left;
    if (f.right) memory.right = change.right;
    if (f.note) memory.note = change.note;
    if (f.baseNote) memory.baseNote = change.baseNote;
    if (f.sample) memory.sample = change.sample;
    memory.envelope = core::withHalvesOf(memory.envelope, change.envelope, f.attackDecay, f.sustainRelease);
    memory.seen = {memory.seen.left || f.left,         memory.seen.right || f.right,   memory.seen.note || f.note,   memory.seen.baseNote || f.baseNote,
                   memory.seen.sample || f.sample,     memory.seen.attackDecay || f.attackDecay,   memory.seen.sustainRelease || f.sustainRelease};
    if (lastOn_[voice] > index_) return;   // the voice starts later in the tick: the start takes what it has now
    if (f.sample || f.attackDecay || f.sustainRelease) ++state_.counts.unusedFields;
    if (!f.left && !f.right && !f.note) return;
    audio::ChangeVoice command;
    command.voice = voice;
    if (f.left) command.left = memory.left;
    if (f.right) command.right = memory.right;
    if (f.note) command.pitch = noteOf(memory.note, memory.baseNote);
    out_.push_back(command);
  }

  void apply(const sim::VoiceKey& key) {
    if (!voiceOk(key.voice)) {
      ++state_.counts.badVoice;
      return;
    }
    if (SoundStreams::isStreamVoice(key.voice)) return;   // the stream's own events start and stop it; the driver's stream voices run on whatever the key says (the report: `report`)
    const auto voice = static_cast<std::uint32_t>(key.voice);
    VoiceMemory& memory = state_.voices[voice];
    if (!key.on) {
      memory.keyedOn = false;
      out_.push_back(audio::ReleaseVoice{voice});
      return;
    }
    if (!allSeen(memory.seen)) ++state_.counts.startWithoutFields;
    audio::StartVoice command;
    command.voice = voice;
    command.sample = memory.sample;
    command.pitch = noteOf(memory.note, memory.baseNote);
    command.left = memory.left;
    command.right = memory.right;
    command.envelope = memory.envelope;
    command.reverbSend = memory.reverb;
    out_.push_back(command);
    memory.keyedOn = true;
  }

  void apply(const sim::VoiceReverb& reverb) {
    if (!voiceOk(reverb.voice)) {
      ++state_.counts.badVoice;
      return;
    }
    if (SoundStreams::isStreamVoice(reverb.voice)) {   // taken by the stream's next start; the mixer has no send to change on a playing stream
      state_.streams.apply(reverb);
      return;
    }
    const auto voice = static_cast<std::uint32_t>(reverb.voice);
    state_.voices[voice].reverb = reverb.on;
    out_.push_back(audio::SetVoiceReverb{voice, reverb.on});
  }

  void apply(const sim::ReverbMode& mode) {
    if (!halfOk(mode.half)) {
      ++state_.counts.badHalf;
      return;
    }
    // The driver's mode number: the game passes it with the clear bit (0x100) set, which the mixer's mode set always does; a negative mode is none (0x295C58's -1: depths only). The event's
    // delay and feedback are not used: the mode's table has the driver's own (audio-host.md 1.5).
    const std::optional<std::uint32_t> number = mode.mode < 0 ? std::nullopt : std::optional<std::uint32_t>(static_cast<std::uint32_t>(mode.mode) & ~sim::kReverbModeBits);   // any other stray bit makes an unknown mode, counted
    pushReverb(state_.reverbs[static_cast<std::size_t>(mode.half)], number, mode.half);
  }

  void apply(const sim::ReverbDepth& depth) {
    if (!halfOk(depth.half)) {
      ++state_.counts.badHalf;
      return;
    }
    ReverbMemory& memory = state_.reverbs[static_cast<std::size_t>(depth.half)];
    memory.depthLeft = depth.left;
    memory.depthRight = depth.right;
    pushReverb(memory, std::nullopt, depth.half);   // depths only: the half keeps its mode and its tail
  }

  void apply(const sim::MasterVolume& master) {
    if ((master.fields & kMasterLeft) != 0) state_.masterLeft = master.left;
    if ((master.fields & kMasterRight) != 0) state_.masterRight = master.right;
    out_.push_back(audio::SetMasterVolume{state_.masterLeft, state_.masterRight});
  }

  // The streamed slots' events and the music's are the streams' own (audio-host.md 8).
  void apply(const sim::StreamClip& clip) { state_.streams.apply(clip, out_); }
  void apply(const sim::StreamMemoryClip& clip) { state_.streams.apply(clip, out_); }
  void apply(const sim::StreamStop& stop) { state_.streams.apply(stop, out_); }
  void apply(const sim::StreamDiscStart& start) { state_.streams.apply(start, out_); }
  void apply(const sim::StreamDiscRun& run) { state_.streams.apply(run, out_); }
  void apply(const sim::StreamDiscPair& pair) { state_.streams.apply(pair, out_); }
  void apply(const sim::StreamDiscStop& stop) { state_.streams.apply(stop, out_); }

  void pushReverb(const ReverbMemory& memory, std::optional<std::uint32_t> mode, std::int32_t half) {
    out_.push_back(audio::SetReverb{mode, memory.depthLeft, memory.depthRight, static_cast<std::uint32_t>(half)});
  }

  State& state_;
  std::span<const sim::SoundEvent> events_;
  std::vector<audio::Command>& out_;
  std::array<int, audio::kVoiceCount> lastOn_{};   // the index of the last key-on of each voice in the tick's events, -1 for none
  int index_ = 0;
};

// The driver's key status before the first block: its voices at rest (0), its stream voices running over silence.
sim::SoundReport atRest() {
  sim::SoundReport at;
  for (std::size_t v = 0; v < audio::kVoiceCount; ++v)
    if (SoundStreams::isStreamVoice(static_cast<std::int32_t>(v))) at.voices[v] = SoundStreams::report();
  return at;
}

}  // namespace

struct SoundAdapter::Impl {
  explicit Impl(const SoundAdapterCounts& before = {}) : taken(atRest()), carried(before) { commands.reserve(256); }
  State state;
  std::vector<audio::Command> commands;
  sim::SoundReport taken;        // the report of the last tick's block, which the game reads a tick later (`readBack`)
  SoundAdapterCounts carried;    // the counts of the runs before the last `restart`
};

SoundAdapter::SoundAdapter() : impl_(std::make_unique<Impl>()) {}
SoundAdapter::~SoundAdapter() = default;

void SoundAdapter::restart() {
  impl_ = std::make_unique<Impl>(counts());
  if (packageBound_) impl_->state.streams.bindPackage();
}

void SoundAdapter::bindClipPackage() {
  packageBound_ = true;
  impl_->state.streams.bindPackage();
}

std::span<const audio::Command> SoundAdapter::translate(std::span<const sim::SoundEvent> events) {
  impl_->commands.clear();
  Translator(impl_->state, events, impl_->commands).run();
  return impl_->commands;
}

sim::SoundReport SoundAdapter::report(const std::array<audio::VoiceState, audio::kVoiceCount>& voices) const {
  const State& state = impl_->state;
  sim::SoundReport report;
  for (std::size_t v = 0; v < audio::kVoiceCount; ++v) {
    if (SoundStreams::isStreamVoice(static_cast<std::int32_t>(v))) {
      report.voices[v] = SoundStreams::report();
      continue;
    }
    const VoiceMemory& memory = state.voices[v];
    // The driver's key status (fields-sound.md 15): bit 0 the key is held, bit 1 the key and the mixer's voice disagree: a held key on a voice that has ended (3), a released key on a
    // voice that still sounds, its release (2). A voice at rest, or one whose key is held over a sounding voice, has no second bit.
    const bool sounding = voices[v] != audio::VoiceState::Off;
    std::uint8_t word = memory.keyedOn ? sim::kReportOn : 0;
    if (memory.keyedOn != sounding) word |= sim::kReportKeyDisagrees;
    report.voices[v] = word;
  }
  return report;
}

sim::StreamProgress SoundAdapter::progress(const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams) { return impl_->state.streams.progress(streams); }

SoundReadBack SoundAdapter::readBack(const std::array<audio::VoiceState, audio::kVoiceCount>& voices, const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams) {
  SoundReadBack back;
  back.report = impl_->taken;   // the driver answers a batch a tick after the flush made it: the game reads in the tick after next what this tick's block made
  impl_->taken = report(voices);
  back.progress = progress(streams);
  return back;
}

SoundAdapterCounts SoundAdapter::counts() const {
  SoundAdapterCounts all = impl_->state.counts;
  const StreamCounts& streams = impl_->state.streams.counts();
  all.memoryClips = streams.memoryClips;
  all.badStream = streams.badStream;
  all += impl_->carried;
  return all;
}

}  // namespace kamata::host
