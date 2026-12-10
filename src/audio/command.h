#pragma once
// The contract between whatever decides what sounds and the mixer (docs/K4_PLAN.md decision 4): the commands a tick hands to `audio::Mixer`, as plain values. Nothing here knows
// the simulation or the driver's encoding; the adapter in `src/host` turns the simulation's sound events into these, and a test or a tool writes them directly.
// Behaviour and units: docs/behaviour/audio-mixer.md.
#include <cstdint>
#include <optional>
#include <variant>

#include "core/sound_envelope.h"
#include "audio/pitch.h"
#include "audio/sample_source.h"
#include "core/sample_ref.h"

namespace kamata::audio {

// The mixer plays up to this many voices at once, numbered from 0 (the game's allocator hands out 48). They are two halves of 24, each with its own reverb (behaviour 8.1).
constexpr std::uint32_t kVoiceCount = 48;
constexpr std::uint32_t kHalfCount = 2;
constexpr std::uint32_t kVoicesPerHalf = kVoiceCount / kHalfCount;
// The half the streams' voices are in (the second core's, bits 21 to 23): a stream's reverb send goes to this half's reverb (behaviour 8.2).
constexpr std::uint32_t kStreamHalf = kHalfCount - 1;

// The streams play beside the voices, in this many slots (the game runs a stream on three voices, bits 21 to 23 of its second half; docs/behaviour/audio-mixer.md 9.1).
constexpr std::uint32_t kStreamSlotCount = 3;
// The pitch the game gives the streams' voices (0xEB3 is 44,098 Hz of 48,000: the streams are recorded at 44,100 Hz).
constexpr std::uint16_t kStreamPitch = 0xEB3;

// A level as the game states it: a signed number, 0x3FFF full, 0 silent, a negative one inverts the sound's sign (docs/behaviour/audio-mixer.md 2).
constexpr std::int32_t kFullLevel = 0x3FFF;

// Starts a sound on a voice, in place of what the voice was doing. The envelope is the tone's, as the bank reader gives it. The voice is silent when the sample is not in the
// source. `reverbSend` sends the voice's output to the reverb of its half (behaviour 8.2).
struct StartVoice {
  std::uint32_t voice = 0;
  core::SampleRef sample;
  Pitch pitch = PitchRatio{};
  std::int16_t left = 0;
  std::int16_t right = 0;
  core::SoundEnvelope envelope;
  bool reverbSend = false;

  bool operator==(const StartVoice&) const = default;
};

// Changes what a playing voice sounds like, the fields that are set; the others stay. A voice that is not sounding ignores it.
struct ChangeVoice {
  std::uint32_t voice = 0;
  std::optional<Pitch> pitch;
  std::optional<std::int16_t> left;
  std::optional<std::int16_t> right;

  bool operator==(const ChangeVoice&) const = default;
};

// Lets a voice's envelope go to its release (the voice stays until it has died away). A voice that is off or already releasing ignores it.
struct ReleaseVoice {
  std::uint32_t voice = 0;

  bool operator==(const ReleaseVoice&) const = default;
};

// Silences a voice now, with no release.
struct StopVoice {
  std::uint32_t voice = 0;

  bool operator==(const StopVoice&) const = default;
};

// The level of the whole mix, per side (full at the start).
struct SetMasterVolume {
  std::int16_t left = kFullLevel;
  std::int16_t right = kFullLevel;

  bool operator==(const SetMasterVolume&) const = default;
};

// Turns the reverb send of a voice on or off (the game's per-voice mask, ORACLE_SOUND.md 4); any voice, playing or not; the next `StartVoice` of the voice sets it again.
struct SetVoiceReverb {
  std::uint32_t voice = 0;
  bool on = false;

  bool operator==(const SetVoiceReverb&) const = default;
};

// The reverb of one half of the voices: its mode when there is one (the driver's mode number: setting one empties the reverb, as the driver's mode set does), and how much of the wet
// output comes back on each side, the console's depth registers (0x7FFF is nearly full, a negative one inverts; docs/behaviour/audio-mixer.md 8). With no mode the half keeps the one it
// has and its tail.
struct SetReverb {
  std::optional<std::uint32_t> mode;
  std::int16_t depthLeft = 0;
  std::int16_t depthRight = 0;
  std::uint32_t half = 0;

  bool operator==(const SetReverb&) const = default;
};

// Starts a stream of the disc in a slot, in place of what the slot was playing (docs/behaviour/audio-mixer.md 9). `entry` is the archive entry, `channels` how many it has (the
// caller says: 2, and 4 for entries 2 and 4). `pair` picks which two channels are heard: pair 0 is channels 0 and 1, pair 1 channels 2 and 3; a one-channel clip is heard on
// both sides. The levels are the voice's: left and right.
struct StartStream {
  std::uint32_t slot = 0;
  std::uint32_t entry = 0;
  std::uint32_t channels = 2;
  std::uint32_t pair = 0;
  Pitch pitch = PitchRatio{kStreamPitch};
  std::int16_t left = kFullLevel;
  std::int16_t right = kFullLevel;
  bool reverbSend = false;

  bool operator==(const StartStream&) const = default;
};

// Silences a stream slot now.
struct StopStream {
  std::uint32_t slot = 0;

  bool operator==(const StopStream&) const = default;
};

// Sets the levels of a playing stream.
struct SetStreamLevel {
  std::uint32_t slot = 0;
  std::int16_t left = kFullLevel;
  std::int16_t right = kFullLevel;

  bool operator==(const SetStreamLevel&) const = default;
};

// Switches which two channels of a playing four-channel stream are heard (`StartStream::pair`), from the next piece the slot pulls from its feed: what is already pulled plays out, as the console's
// change of the channel offset reaches the pages it loads next (the game's `0x2A12F0`: the status report's and the garage's car loop to their engine loop, Kamata#23). A slot that is not playing ignores it; a pair
// the playing stream does not have (a clip, a two-channel stream) is ignored and counted as a bad stream command (`Mixer::ignored`).
struct SetStreamPair {
  std::uint32_t slot = 0;
  std::uint32_t pair = 0;

  bool operator==(const SetStreamPair&) const = default;
};

using Command = std::variant<StartVoice, ChangeVoice, ReleaseVoice, StopVoice, SetMasterVolume, SetVoiceReverb, SetReverb, StartStream, StopStream, SetStreamLevel, SetStreamPair>;

}  // namespace kamata::audio
