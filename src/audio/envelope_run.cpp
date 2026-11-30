#include "audio/envelope_run.h"

#include <algorithm>

namespace kamata::audio {
namespace {
// docs/behaviour/audio-mixer.md 4.2 (ours, not derived from any console table): 2^(k/4) * 4096 for the four quarter-octave steps of a rate that doubles every four.
constexpr std::uint64_t kQuarterOctave[4] = {4096, 4871, 5793, 6889};

std::uint32_t clampedLength(std::uint64_t frames) { return static_cast<std::uint32_t>(std::min<std::uint64_t>(std::max<std::uint64_t>(frames, 1), kEnvelopeLongest)); }

// The frames a segment takes to cross the whole range when its rate doubles the length every step: `base << rate`.
std::uint32_t lengthByOctaves(std::uint32_t rate, std::uint32_t base) {
  if (rate > 24) return kEnvelopeLongest;
  return clampedLength(static_cast<std::uint64_t>(base) << rate);
}

// The same when the rate doubles the length every four steps, the steps between on the table's ratios.
std::uint32_t lengthByQuarterOctaves(std::uint32_t rate, std::uint32_t base) {
  if (rate / 4 > 24) return kEnvelopeLongest;
  return clampedLength(((static_cast<std::uint64_t>(base) * kQuarterOctave[rate % 4]) << (rate / 4)) >> 12);
}

// The shapes of 4.3, as the fraction of the way (0 to kEnvelopeFull) a segment has made at a fraction of its length.
std::uint64_t shape(core::EnvelopeCurve curve, std::uint64_t x) {
  if (curve == core::EnvelopeCurve::Linear) return x;
  const std::uint64_t left = kEnvelopeFull - x;
  return kEnvelopeFull - ((left * left) >> 16);
}

}  // namespace

void EnvelopeRun::start(const core::SoundEnvelope& envelope) {
  envelope_ = envelope;
  level_ = 0;
  enter(Phase::Attack);
}

void EnvelopeRun::release() {
  if (phase_ == Phase::Release || phase_ == Phase::Done) return;
  enter(Phase::Release);
}

void EnvelopeRun::enter(Phase phase) {
  phase_ = phase;
  switch (phase) {
    case Phase::Attack:
      level_ = 0;
      beginSegment(kEnvelopeFull, lengthByQuarterOctaves(std::min<std::uint32_t>(envelope_.attackRate, 127), 1), envelope_.attackCurve);
      break;
    case Phase::Decay: {
      const std::uint32_t target = (std::min<std::uint32_t>(envelope_.sustainLevel, 15) + 1) * (kEnvelopeFull / 16);
      beginSegment(std::min(target, kEnvelopeFull), lengthByOctaves(std::min<std::uint32_t>(envelope_.decayRate, 15), 8), core::EnvelopeCurve::Exponential);
      if (length_ == 0) enter(Phase::Sustain);  // a decay that ends where it starts
      break;
    }
    case Phase::Sustain:
      beginSegment(envelope_.sustainDirection == core::EnvelopeDirection::Rise ? kEnvelopeFull : 0, lengthByQuarterOctaves(std::min<std::uint32_t>(envelope_.sustainRate, 127), 8), envelope_.sustainCurve);
      break;
    case Phase::Release:
      beginSegment(0, lengthByOctaves(std::min<std::uint32_t>(envelope_.releaseRate, 31), 2), envelope_.releaseCurve);
      if (length_ == 0) phase_ = Phase::Done;  // released from silence
      break;
    case Phase::Done:
      break;
  }
}

// A segment from the level it begins at to `to`, as long as the whole range's length scaled by the part of the range it crosses (at least a frame); none when it crosses nothing.
void EnvelopeRun::beginSegment(std::uint32_t to, std::uint32_t fullLengthFrames, core::EnvelopeCurve curve) {
  from_ = level_;
  to_ = to;
  curve_ = curve;
  position_ = 0;
  const std::uint64_t distance = from_ > to_ ? from_ - to_ : to_ - from_;
  length_ = distance == 0 ? 0 : static_cast<std::uint32_t>(std::max<std::uint64_t>(1, static_cast<std::uint64_t>(fullLengthFrames) * distance / kEnvelopeFull));
}

std::uint32_t EnvelopeRun::valueAt(std::uint32_t position) const {
  if (length_ == 0 || position >= length_) return to_;
  const std::uint64_t x = static_cast<std::uint64_t>(position) * kEnvelopeFull / length_;
  const std::int64_t span = static_cast<std::int64_t>(to_) - static_cast<std::int64_t>(from_);
  return static_cast<std::uint32_t>(static_cast<std::int64_t>(from_) + span * static_cast<std::int64_t>(shape(curve_, x)) / static_cast<std::int64_t>(kEnvelopeFull));
}

std::uint32_t EnvelopeRun::advance() {
  if (phase_ == Phase::Done) return 0;
  if (position_ < length_) ++position_;
  level_ = valueAt(position_);
  if (position_ >= length_) {
    // The segment has given its last level; the next frame is in the next one.
    if (phase_ == Phase::Attack) enter(Phase::Decay);
    else if (phase_ == Phase::Decay) enter(Phase::Sustain);
    else if (phase_ == Phase::Release) phase_ = Phase::Done;
  }
  return level_;
}

}  // namespace kamata::audio
