#pragma once
// The presenter of the deterministic run mode (PLAN 7.1, `--deterministic`, `--shot`, V5 and V7): the display is imaginary, its time is a counter clock that
// moves by one picture's period for each picture, and the picture goes to an offscreen target the caller reads back. One picture to a tick or N, with alpha
// from the table of `advancePacer`. It never waits, so a replay reproduces the run, pictures included, as fast as the machine goes.
#include <memory>

#include "core/clock.h"
#include "render/present/presenter.h"

namespace kamata::render {

class DeterministicPresenter final : public Presenter {
 public:
  // `clock` is advanced by this presenter, once per picture (its only writer: anyone else reading it, such as the frame log, sees the imaginary display's time), and
  // must outlive it; `target` is the output's RGBA8 render target. Throws rhi::Error for a null target.
  DeterministicPresenter(const Pacing& pacing, core::CounterClock& clock, std::shared_ptr<rhi::Texture> target);

  FrameTiming beginFrame() override;
  rhi::Texture& target() override { return *target_; }
  void endFrame() override {}

 private:
  Pacing pacing_;
  core::CounterClock& clock_;
  std::shared_ptr<rhi::Texture> target_;
  PacerState state_;
};

}  // namespace kamata::render
