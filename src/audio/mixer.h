#pragma once
// Kamata's own mixer (docs/K4_PLAN.md decision 4, pieces M1 and M2; behaviour: docs/behaviour/audio-mixer.md): a router over 48 voices (`VoiceBank`), three stream slots
// (`StreamPlayer`) and a reverb for each half of the voices (`ReverbBus`), summed into a stereo bus at 48 kHz under the master level. Single-threaded, and a pure function of the
// commands it is given and the number of frames it is asked for: the same ordered commands give the same samples, on any compiler. Integer arithmetic only.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "assets/sound/reverb_modes.h"
#include "audio/command.h"
#include "audio/output_stage.h"
#include "audio/reverb_bus.h"
#include "audio/sample_source.h"
#include "audio/stream_player.h"
#include "audio/stream_source.h"
#include "audio/voice_bank.h"

namespace kamata::audio {

// How the mixer makes its output. `Flat` is the sum of the sources under the master level and nothing more (the units that assert exact samples); `Game` adds the output stage
// (output_stage.h, behaviour 5.1 and 5.3), which is what the oracle's mix has and what every path that makes the game's sound uses. Always named by the caller.
enum class MixerOutput { Flat, Game };

class Mixer {
 public:
  // `source` and `streams` must outlive the mixer. Without a stream source (nullptr) every stream start is counted as a missing stream. The stream source is called from `render` and
  // must not block (stream_source.h). `reverbModes` are the sound driver's reverb modes, which must outlive the mixer; with none (nullptr) the mixer has no reverb to set and every `SetReverb`
  // that names a mode is counted as an unknown mode (behaviour 8.3).
  explicit Mixer(const SampleSource& source, const StreamSource* streams, MixerOutput output, const assets::ReverbModes* reverbModes = nullptr);

  // Applies the commands in order and makes no sound: what a mixer is given before its first block (the host's start of the game's reverb).
  void apply(std::span<const Command> commands);

  // Applies the commands in order, then makes `frames` frames of stereo samples (left, right, left, ...) with them. The result is valid until the next call.
  std::span<const std::int16_t> render(std::span<const Command> commands, std::uint32_t frames);

  // The state of each voice after the last render.
  std::array<VoiceState, kVoiceCount> voiceStates() const { return voices_.states(); }

  // The state of each stream slot after the last render: playing, ended or idle, how far in blocks, and the marks byte of the block (docs/behaviour/audio-mixer.md 9.4).
  std::array<StreamStatus, kStreamSlotCount> streamStates() const { return streams_.status(); }

  // What did nothing, by cause, since the mixer was made. A change, a release or a stop of a voice that is off is not counted: it is the normal end of a voice. `streamFailed`
  // is not a command: it is a stream the decoder refused part-way, whose slot ended.
  struct Ignored {
    std::uint64_t badVoice = 0;       // a voice number past the last
    std::uint64_t missingSample = 0;  // a start whose sample the source does not have (the voice is silenced)
    std::uint64_t badHalf = 0;        // a reverb setting for a half past the second
    std::uint64_t unknownMode = 0;    // a reverb mode the driver has no table for, or a mode or a depth that is not zero on a mixer with no tables (nothing is changed: behaviour 8.1)
    std::uint64_t badStream = 0;      // a stream command for a slot past the last, or a pair the entry's channels do not have
    std::uint64_t missingStream = 0;  // a stream start the source cannot open (the slot is silenced)
    std::uint64_t streamFailed = 0;   // a stream that the decoder refused part-way (its slot ended)
  };
  Ignored ignored() const;

 private:
  void apply(const Command& command);
  void apply(const StartVoice& command);
  void apply(const ChangeVoice& command);
  void apply(const ReleaseVoice& command);
  void apply(const StopVoice& command);
  void apply(const SetMasterVolume& command);
  void apply(const SetVoiceReverb& command);
  void apply(const SetReverb& command);
  void apply(const StartStream& command);
  void apply(const StopStream& command);
  void apply(const SetStreamLevel& command);
  void apply(const SetStreamPair& command);
  // Counts what a voice command did; true when it was done.
  bool counted(VoiceBank::Result result);

  VoiceBank voices_;
  StreamPlayer streams_;
  ReverbBus reverbs_;
  std::int32_t masterLeft_ = kFullLevel;
  std::int32_t masterRight_ = kFullLevel;
  std::optional<OutputStage> stage_;  // the game's output, or none (flat)
  Ignored ignored_;  // streamFailed is the player's, joined in `ignored()`
  std::vector<std::int32_t> busLeft_;
  std::vector<std::int32_t> busRight_;
  std::vector<std::int16_t> output_;
};

}  // namespace kamata::audio
