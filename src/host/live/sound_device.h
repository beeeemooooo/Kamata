#pragma once
// The audio device of the windowed run (K4_PLAN decision 10; docs/behaviour/audio-host.md 5): SDL3's default playback device, opened for 48 kHz 16-bit stereo, whose callback only
// copies from the ring the tick loop writes (silence where the ring is short). It plays nothing of its own and holds no state but the stream.
#include <memory>

#include "core/outcome.h"
#include "host/audio_ring.h"

namespace kamata::host::live {

class SoundDevice {
 public:
  // Opens the default playback device and starts it. `ring` must outlive the device. Fails, saying why, when the system has no audio device or SDL cannot start its audio.
  static core::Outcome<std::unique_ptr<SoundDevice>> open(AudioRing& ring);
  ~SoundDevice();
  // Stops or restarts the device (a run with no input focus is suspended, ours, race-flow-host.md 5): the ring keeps what it holds and the callback is not called while it is paused.
  void pause(bool paused);
  // The hold of the run (`host/run_hold.h`): while held, the device keeps running but plays `holdLane` instead of the game's ring, so the game goes quiet at once, keeping what it had written, and a sound of the
  // host's own (the settings menu's cues) can still be heard. The lane is empty (silence) until something writes to it; the writer is the loop's thread, the reader the device's callback. Released: the game's ring again.
  void hold(bool held);
  AudioRing& holdLane();
  SoundDevice(const SoundDevice&) = delete;
  SoundDevice& operator=(const SoundDevice&) = delete;

 private:
  SoundDevice() = default;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::host::live
