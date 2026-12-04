#pragma once
// A frame sink that checks the inputs of the temporal resolve on every picture it draws (K3 plan section 1, "first-frame TAA inputs"; `render::checkTaaInputs`): after the picture is
// recorded and the GPU is done with it, the jittered colour, the motion vectors, the reactive mask and the HUD target are read back and tested, the depth target's presence and the
// frame's jitter too (the colour must hold light, the vectors be numbers, the projection be jittered, the HUD be a race HUD). The first picture that fails ends the run with a message naming it. Slow (four read-backs a picture): the deterministic run's `--check-inputs`.
#include <array>
#include <cstdint>

#include "host/live/recorder_sink.h"
#include "host/race_loop.h"
#include "render/frame/frame_recorder.h"
#include "render/present/presenter.h"

namespace kamata::host::live {

class CheckingSink final : public FrameSink {
 public:
  // Draws through its own `RecorderSink` (so the targets it reads are the ones the pictures were drawn with); `jitterExpected` is the frame builder's setting. `recorder` and `presenter`
  // must outlive the sink.
  CheckingSink(render::FrameRecorder& recorder, render::Presenter& presenter, std::uint32_t finalUse, bool jitterExpected, ScreenPictures* screens = nullptr)
      : inner_(recorder, presenter, finalUse, screens), recorder_(recorder), jitterExpected_(jitterExpected) {}

  core::Outcome<std::uint64_t> draw(const render::CommandStream* stream, SceneId scene) override;
  // A picture of a screen has no resolve inputs to check.
  core::Outcome<std::uint64_t> drawScreen(const ScreenPicture& picture, bool newTick) override { return inner_.drawScreen(picture, newTick); }
  // The settings menu's page is drawn over the picture after its inputs were checked.
  core::Outcome<std::uint64_t> drawOverlay(const OverlayPicture& picture) override { return inner_.drawOverlay(picture); }
  const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const override { return inner_.passTimes(); }
  std::uint64_t firstFence() const override { return inner_.firstFence(); }

  std::uint64_t checked() const { return checked_; }   // the pictures whose inputs passed (a picture of nothing has none)

 private:
  RecorderSink inner_;
  render::FrameRecorder& recorder_;
  bool jitterExpected_;
  std::uint64_t checked_ = 0;
  std::uint64_t pictures_ = 0;
};

}  // namespace kamata::host::live
