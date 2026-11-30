#pragma once
// One voice's loudness in time, made from a tone's named envelope fields (docs/behaviour/audio-mixer.md 4): a run of segments (attack, decay, sustain, release), each with its
// length in frames computed when the segment begins and a shape that is a function of the position in it. There is no counter stepped by a rate: the length is known, and
// so is the level at any frame of it. Integer arithmetic only.
#include <cstdint>

#include "core/sound_envelope.h"

namespace kamata::audio {

// A level of the envelope: 0 silent, kEnvelopeFull the tone's full loudness.
constexpr std::uint32_t kEnvelopeFull = 1u << 16;

// The longest segment, in frames (a rate that would make a longer one holds the level for this long, which no sound outlasts).
constexpr std::uint32_t kEnvelopeLongest = 1u << 30;

class EnvelopeRun {
 public:
  // Begins the attack from silence.
  void start(const core::SoundEnvelope& envelope);
  // Begins the release from where the level is. Ignored while releasing and when done.
  void release();
  // The level of the next frame, and the run's position moves to it.
  std::uint32_t advance();

  bool releasing() const { return phase_ == Phase::Release; }
  // The release has reached silence (a run that has not started is done).
  bool done() const { return phase_ == Phase::Done; }

 private:
  enum class Phase : std::uint8_t { Attack, Decay, Sustain, Release, Done };

  void enter(Phase phase);
  void beginSegment(std::uint32_t to, std::uint32_t fullLength, core::EnvelopeCurve curve);
  std::uint32_t valueAt(std::uint32_t position) const;

  core::SoundEnvelope envelope_;
  Phase phase_ = Phase::Done;
  std::uint32_t level_ = 0;     // the last level advance() gave
  std::uint32_t from_ = 0;      // the segment's first level
  std::uint32_t to_ = 0;        // and its last
  std::uint32_t length_ = 0;    // its length in frames; 0 for a level that is held
  std::uint32_t position_ = 0;  // the frames of it already given
  core::EnvelopeCurve curve_ = core::EnvelopeCurve::Linear;
};

}  // namespace kamata::audio
