#include "render/present/deterministic_presenter.h"

#include <utility>

#include "rhi/error.h"

namespace kamata::render {

DeterministicPresenter::DeterministicPresenter(const Pacing& pacing, core::CounterClock& clock, std::shared_ptr<rhi::Texture> target)
    : pacing_(pacing), clock_(clock), target_(std::move(target)) {
  if (!target_) rhi::fail(rhi::kLimitExceeded, "the deterministic presenter has no target to draw into", __FILE__, __LINE__);
}

FrameTiming DeterministicPresenter::beginFrame() {
  // The picture appears one period after the last one: the clock is the display.
  const PacerStep step = advancePacer(pacing_, state_, clock_.now());
  state_ = step.next;
  clock_.advance(pacing_.framePeriod);
  return step.timing;
}

}  // namespace kamata::render
