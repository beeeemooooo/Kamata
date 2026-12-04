#pragma once
// `--shot-range A-B` (ours, a developer's option for footage of the deterministic run): a frame sink that draws through another one and, after the last picture of each tick from A to B (`RangePictures`), reads the offscreen target
// back and writes it to `<--out stem>-<tick, 6 digits>.png` (picture_file.h). A tick with no camera is drawn black like any picture of nothing, written, and said once. The simulation, the pictures and the hashes of the
// run are the inner sink's: the sink reads the target and changes nothing.
#include <array>
#include <cstdint>
#include <functional>

#include "core/outcome.h"
#include "host/hash_chain.h"
#include "host/live/picture_file.h"
#include "host/race_loop.h"
#include "host/shot_range.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

// What the range wrote.
struct ShotRangeSummary {
  std::uint64_t written = 0;     // the pictures written
  std::uint64_t black = 0;       // of them, those of a tick with no camera
  std::uint64_t firstHash = 0;   // the pixel hash of the first and the last
  std::uint64_t lastHash = 0;
  HashChain chain;               // every written picture's pixel hash, in order
};

class ShotRangeSink final : public FrameSink {
 public:
  // `inner`, `device` and `target` (the texture the inner sink draws into) must outlive the sink. `ticksRun` says how many ticks the run has stepped so far (a picture drawn after the first tick is tick 0's).
  ShotRangeSink(FrameSink& inner, rhi::Device& device, rhi::Texture& target, std::function<std::uint64_t()> ticksRun, const ShotRange& range, std::uint32_t picturesPerTick, PictureSeries series)
      : inner_(inner), device_(device), target_(target), ticksRun_(std::move(ticksRun)), pictures_(range, picturesPerTick), series_(std::move(series)) {}

  core::Outcome<std::uint64_t> draw(const render::CommandStream* stream, SceneId scene) override;
  core::Outcome<std::uint64_t> drawViews(const render::FrameViews& views, SceneId scene) override;
  core::Outcome<std::uint64_t> drawScreen(const ScreenPicture& picture, bool newTick) override { return inner_.drawScreen(picture, newTick); }
  core::Outcome<std::uint64_t> drawOverlay(const OverlayPicture& picture) override { return inner_.drawOverlay(picture); }
  const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const override { return inner_.passTimes(); }
  std::uint64_t firstFence() const override { return inner_.firstFence(); }

  const ShotRangeSummary& summary() const { return summary_; }

 private:
  // After a picture was drawn (`fence` its result): writes it when it is the last of a tick of the range. `blank`: a picture of nothing.
  core::Outcome<std::uint64_t> afterPicture(core::Outcome<std::uint64_t> fence, bool blank);

  FrameSink& inner_;
  rhi::Device& device_;
  rhi::Texture& target_;
  std::function<std::uint64_t()> ticksRun_;
  RangePictures pictures_;
  PictureSeries series_;
  bool saidBlank_ = false;
  ShotRangeSummary summary_;
};

}  // namespace kamata::host::live
