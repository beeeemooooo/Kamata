#include "host/audio_ring.h"

#include <algorithm>

namespace kamata::host {

namespace {

std::uint32_t roundUp(std::uint32_t value) {
  std::uint32_t n = 1;
  while (n < value) n <<= 1;
  return n;
}

}  // namespace

AudioRing::AudioRing(std::uint32_t capacityFrames, std::uint32_t primeFrames) {
  const std::uint32_t frames = roundUp(std::max(capacityFrames, 1u));
  samples_.assign(static_cast<std::size_t>(frames) * 2, 0);
  mask_ = frames - 1;
  prime_ = std::min(primeFrames, frames);
}

std::uint32_t AudioRing::queuedFrames() const {
  return static_cast<std::uint32_t>(written_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire));
}

bool AudioRing::write(std::span<const std::int16_t> samples) {
  if (samples.size() % 2 != 0) return false;
  const std::uint64_t frames = samples.size() / 2;
  const std::uint64_t written = written_.load(std::memory_order_relaxed);
  const std::uint64_t queued = written - read_.load(std::memory_order_acquire);
  if (queued + frames > static_cast<std::uint64_t>(mask_) + 1) {
    overruns_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  for (std::uint64_t i = 0; i < frames; ++i) {
    const std::size_t at = static_cast<std::size_t>((written + i) & mask_) * 2;
    samples_[at] = samples[static_cast<std::size_t>(i) * 2];
    samples_[at + 1] = samples[static_cast<std::size_t>(i) * 2 + 1];
  }
  written_.store(written + frames, std::memory_order_release);
  if (!primed_.load(std::memory_order_relaxed) && written + frames >= prime_) primed_.store(true, std::memory_order_release);
  return true;
}

std::uint32_t AudioRing::read(std::span<std::int16_t> out) {
  const std::uint64_t wanted = out.size() / 2;
  std::fill(out.begin(), out.end(), std::int16_t{0});
  if (!primed_.load(std::memory_order_acquire)) return 0;
  const std::uint64_t read = read_.load(std::memory_order_relaxed);
  const std::uint64_t queued = written_.load(std::memory_order_acquire) - read;
  const std::uint64_t frames = std::min(wanted, queued);
  for (std::uint64_t i = 0; i < frames; ++i) {
    const std::size_t at = static_cast<std::size_t>((read + i) & mask_) * 2;
    out[static_cast<std::size_t>(i) * 2] = samples_[at];
    out[static_cast<std::size_t>(i) * 2 + 1] = samples_[at + 1];
  }
  read_.store(read + frames, std::memory_order_release);
  if (frames < wanted) underruns_.fetch_add(1, std::memory_order_relaxed);
  return static_cast<std::uint32_t>(frames);
}

}  // namespace kamata::host
