#include "host/demo_stage.h"

#include <chrono>
#include <exception>
#include <utility>

#include "host/demo_race.h"

namespace kamata::host {

namespace {

// The same demo to the last word the race is made of: its start blocks encode equal, so the race in place needs no load.
bool sameDemo(const DemoPlan& a, const DemoPlan& b) { return encodeRaceStart(demoRaceStart(a)) == encodeRaceStart(demoRaceStart(b)); }

}  // namespace

DemoStage::DemoStage(const DemoPlan& firstPlan, const DemoPlanner& planner, const RaceOptions& options, std::string disc, AudioRing* ring, const core::Clock& clock, SceneGpu& gpu, bool holdLateLoad)
    : currentPlan_(firstPlan), nextPlan_(firstPlan), planned_(true), gpu_(gpu), options_(options), disc_(std::move(disc)), ring_(ring), clock_(clock), planner_(planner), swap_(gpu, holdLateLoad, options.refusesRayTracingDowngrade()) {}

void DemoStage::lendRing(PreparedRace& race) const {
  if (ring_ != nullptr && race.sound) race.sound->borrowOutput(*ring_);
}

void DemoStage::prefetch() {
  if (!planned_) {
    planned_ = true;
    nextPlan_ = planner_.next();
  }
  if (launched_) return;
  launched_ = true;
  if (current_ && sameDemo(nextPlan_, currentPlan_) && current_->source.start().soundSteps == sounds_) {   // the demo in place is the one chosen, at these volumes: no load
    swap_.keepInPlace();
    return;
  }
  swap_.launch([options = options_, disc = disc_, plan = nextPlan_, sounds = sounds_, &clock = clock_]() -> core::Outcome<std::unique_ptr<PreparedRace>> {
    auto made = prepareDemoRace(options, disc, clock, plan, {}, sounds);
    if (!made.ok()) return core::Outcome<std::unique_ptr<PreparedRace>>::failure(made.error);
    return core::Outcome<std::unique_ptr<PreparedRace>>::success(std::make_unique<PreparedRace>(std::move(made.value)));
  });
}

void DemoStage::release() {
  swap_.abandon();
  launched_ = false;
  if (!current_) return;
  gpu_.retire();   // not drawn until the next demo is put in place (the demo's screen draws it only after a wait's `finish`)
  if (current_->sound) current_->sound->dropOutput();   // freed on another task: it must not keep a pointer into the ring
  swap_.freeLater(std::move(current_));
}

bool DemoStage::beginPreview(std::int32_t group, std::int32_t timeOfDay) {
  if (previewing_) return true;
  const std::optional<DemoPlan> preview = planner_.preview(group, timeOfDay);
  if (!preview) return false;
  swap_.abandon();   // an attract load under way is not the one wanted now (its plan stays the next: `heldNext_`)
  heldNext_ = planned_ ? std::optional<DemoPlan>(nextPlan_) : std::nullopt;
  nextPlan_ = *preview;
  planned_ = true;
  launched_ = false;
  previewing_ = true;
  prefetch();
  return true;
}

void DemoStage::endPreview() {
  if (!previewing_) return;
  previewing_ = false;
  release();   // the preview's race and scene go; the attract loads its next demo behind its own wait
  planned_ = heldNext_.has_value();
  if (heldNext_) nextPlan_ = *heldNext_;
  heldNext_.reset();
}

const DemoPlan& DemoStage::beginNext() {
  prefetch();
  return nextPlan_;
}

bool DemoStage::poll() { return !planned_ || swap_.poll(nextPlan_.wait.loadTicks); }

core::Status DemoStage::finish() {
  if (!planned_) return core::done();
  planned_ = false;
  launched_ = false;
  // (the builder follows the window's size when it next builds, `RaceLoop`; with no demo in place the load's size is the run's)
  auto fresh = current_ ? swap_.finish(current_->frames->settings().renderWidth, current_->frames->settings().renderHeight) : swap_.finish(options_.width, options_.height);
  if (!fresh.ok()) return core::failed(fresh.error);
  if (fresh.value == nullptr) {
    if (!current_) return core::failed("no demo was loaded for the wait");
    currentPlan_ = nextPlan_;   // the demo in place is the one chosen (its session was restarted when the last run of it ended)
    return core::done();
  }
  std::unique_ptr<PreparedRace> old = std::move(current_);
  current_ = std::move(fresh.value);
  lendRing(*current_);
  currentPlan_ = nextPlan_;
  if (old) {
    if (old->sound) old->sound->dropOutput();   // it is freed on another task: it must not keep a pointer into the ring
    swap_.freeLater(std::move(old));
  }
  return core::done();
}

}  // namespace kamata::host
