#include "host/live/sound_device.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <string>

#include "audio/timing.h"

namespace kamata::host::live {

namespace {
constexpr std::uint32_t kHoldLaneFrames = 4096;   // a power of two: 85 ms, room for a menu's cue
}

struct SoundDevice::Impl {
  AudioRing* ring = nullptr;
  AudioRing lane{kHoldLaneFrames, 0};   // what the device plays while the run is held (`hold`)
  std::atomic<bool> held{false};
  SDL_AudioStream* stream = nullptr;
  bool started = false;

  // SDL asks for `additional` bytes: hand it frames from the ring (silence where the ring is short), a fixed-size chunk at a time so that the callback never allocates.
  static void SDLCALL callback(void* userdata, SDL_AudioStream* stream, int additional, int) {
    auto* self = static_cast<Impl*>(userdata);
    constexpr std::size_t kChunkSamples = 2048;
    std::int16_t chunk[kChunkSamples];
    std::size_t left = additional > 0 ? static_cast<std::size_t>(additional) / sizeof(std::int16_t) : 0;
    while (left > 0) {
      const std::size_t samples = left < kChunkSamples ? left : kChunkSamples;
      (self->held.load(std::memory_order_relaxed) ? self->lane : *self->ring).read(std::span<std::int16_t>(chunk, samples));
      SDL_PutAudioStreamData(stream, chunk, static_cast<int>(samples * sizeof(std::int16_t)));
      left -= samples;
    }
  }
};

core::Outcome<std::unique_ptr<SoundDevice>> SoundDevice::open(AudioRing& ring) {
  using Result = core::Outcome<std::unique_ptr<SoundDevice>>;
  std::unique_ptr<SoundDevice> out(new SoundDevice());
  out->impl_ = std::make_unique<Impl>();
  out->impl_->ring = &ring;
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return Result::failure(std::string("SDL could not start its audio system: ") + SDL_GetError());
  out->impl_->started = true;
  SDL_AudioSpec spec;
  SDL_zero(spec);
  spec.format = SDL_AUDIO_S16;
  spec.channels = 2;
  spec.freq = static_cast<int>(audio::kSampleRate);
  out->impl_->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Impl::callback, out->impl_.get());
  if (out->impl_->stream == nullptr) return Result::failure(std::string("SDL could not open the audio device: ") + SDL_GetError());
  if (!SDL_ResumeAudioStreamDevice(out->impl_->stream)) return Result::failure(std::string("SDL could not start the audio device: ") + SDL_GetError());
  return Result::success(std::move(out));
}

void SoundDevice::pause(bool paused) {
  if (impl_->stream == nullptr) return;
  if (paused) SDL_PauseAudioStreamDevice(impl_->stream);
  else SDL_ResumeAudioStreamDevice(impl_->stream);
}

void SoundDevice::hold(bool held) { impl_->held.store(held, std::memory_order_relaxed); }

AudioRing& SoundDevice::holdLane() { return impl_->lane; }

SoundDevice::~SoundDevice() {
  if (!impl_) return;
  if (impl_->stream != nullptr) SDL_DestroyAudioStream(impl_->stream);   // closes the device; the callback does not run after it returns
  if (impl_->started) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace kamata::host::live
