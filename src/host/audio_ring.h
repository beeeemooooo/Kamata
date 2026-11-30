#pragma once
// The hand-over between the tick loop's thread and the audio device's callback (K4_PLAN decision 10; docs/behaviour/audio-host.md 5): a single-producer, single-consumer ring of
// stereo frames. The tick loop writes a tick's block whole or not at all; the device's callback reads what it is asked for and gets silence for the rest. Neither side waits, locks
// or allocates after the ring is made. The counters are what the run says of its own pacing. No SDL: the device (`host/live/sound_device`) is one user, a test the other.
#include <atomic>
#include <cstdint>
#include <span>
#include <vector>

#include "audio/timing.h"

namespace kamata::host {

// The windowed run's buffer between the tick loop and the device (docs/behaviour/audio-host.md 5.2): 8,192 frames (a power of two: 10.24 ticks, 170 ms), the device starting once three
// ticks (2,400 frames, 50 ms) are written.
inline constexpr std::uint32_t kRingFrames = 8192;
inline constexpr std::uint32_t kRingPrimeFrames = 3 * audio::kFramesPerTick;

class AudioRing {
 public:
  // The ring holds `capacityFrames` frames (rounded up to a power of two). The reader plays nothing until `primeFrames` have been written once (the buffer between the tick loop's
  // pace and the device's), then plays whatever there is; a prime above the capacity is the capacity (the ring would never start otherwise).
  AudioRing(std::uint32_t capacityFrames, std::uint32_t primeFrames);

  // Producer: all of `samples` (interleaved stereo) or none. False when they do not fit (counted as an overrun) and false, uncounted, for an odd count of samples (half a frame).
  bool write(std::span<const std::int16_t> samples);

  // Consumer: fills `out` with the next frames, or silence where the ring has none (counted as an underrun once the ring has been primed); a trailing odd sample is silence. Returns the frames that were real.
  std::uint32_t read(std::span<std::int16_t> out);

  std::uint64_t underruns() const { return underruns_.load(std::memory_order_relaxed); }   // reads that found the ring short after it was primed (a callback may make more than one)
  std::uint64_t overruns() const { return overruns_.load(std::memory_order_relaxed); }     // blocks the producer dropped because the ring was full
  std::uint32_t queuedFrames() const;

 private:
  std::vector<std::int16_t> samples_;
  std::uint32_t mask_ = 0;
  std::uint32_t prime_ = 0;
  std::atomic<std::uint64_t> written_{0};   // frames ever written (the producer's)
  std::atomic<std::uint64_t> read_{0};      // frames ever read (the consumer's)
  std::atomic<bool> primed_{false};
  std::atomic<std::uint64_t> underruns_{0};
  std::atomic<std::uint64_t> overruns_{0};
};

}  // namespace kamata::host
