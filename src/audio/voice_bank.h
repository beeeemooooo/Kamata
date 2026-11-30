#pragma once
// The 48 voices (docs/behaviour/audio-mixer.md 3 and 4): each plays a decoded sample at a pitch through an envelope and two levels. The bank applies the voice commands and adds
// the voices' frames to the mix target of their half; it knows nothing of the reverb, the streams or the master level.
#include <array>
#include <cstdint>

#include "audio/command.h"
#include "audio/envelope_run.h"
#include "audio/mix_target.h"
#include "audio/play_cursor.h"
#include "audio/sample_source.h"

namespace kamata::audio {

// What a voice is doing, for the simulation's sound flush to read back (K4_PLAN decision 9).
enum class VoiceState : std::uint8_t {
  Off,        // nothing plays: never started, stopped, its sample ended or its release died away
  Sounding,   // playing, from the attack to the sustain
  Releasing   // its envelope is in the release
};

class VoiceBank {
 public:
  // `source` must outlive the bank.
  explicit VoiceBank(const SampleSource& source);

  // What a command did. A change, a release or a stop of a voice that is off is `Done`: it is the normal end of a voice.
  enum class Result : std::uint8_t { Done, BadVoice, MissingSample };
  Result start(const StartVoice& command);
  Result change(const ChangeVoice& command);
  Result release(const ReleaseVoice& command);
  Result stop(const StopVoice& command);
  // Sets the voice's reverb send, whether it plays or not.
  Result setSend(const SetVoiceReverb& command);

  // Adds the next `frames` frames of every sounding voice to the target of its half (`targets[voice / kVoicesPerHalf]`).
  void mix(std::uint32_t frames, const std::array<MixTarget, kHalfCount>& targets);

  std::array<VoiceState, kVoiceCount> states() const;

 private:
  struct Voice {
    const assets::SoundSample* sample = nullptr;
    PlayCursor cursor;
    std::int32_t left = 0;
    std::int32_t right = 0;
    EnvelopeRun envelope;
    VoiceState state = VoiceState::Off;
    bool send = false;  // the voice's output also goes to the reverb of its half
  };

  // Adds one voice's next `frames` frames; the voice turns off at the frame its sample ends or its release reaches silence.
  void addVoice(Voice& voice, std::uint32_t frames, const MixTarget& target);

  const SampleSource& source_;
  std::array<Voice, kVoiceCount> voices_{};
};

}  // namespace kamata::audio
