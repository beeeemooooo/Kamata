#pragma once
// The attract's demos one after the other (docs/behaviour/demo-selector.md 6; D812, D813): the stage owns the demo in place (its `PreparedRace`) and loads the next on another thread. The selector is pure, so the next
// demo is chosen when its wait begins (`prefetch`, called by `beginNext`: the game's demo load runs behind the loading animation, owner 2026-11-24, "load when the original game does it") and its load runs through that wait: the race (data, session, frame builder) and its scene on the GPU (`SceneGpu::prepare`: resources, staging and
// pipelines made on the loader thread; the copies are submitted by `commit`) are ready when the wait ends, or the wait's black tick is held for them (ours takes about 3 s where the wait is 144 ticks). `finish` makes the swap: the GPU's commit first (a failure leaves the old demo in place), then the
// pointer exchange; the old race is freed on a task of its own, and the old scene's GPU resources are kept by the executor until the GPU is done with them. A demo that is the one in place (the same start block) is not
// loaded again. Shutdown while a load runs waits for the loader (up to about 3 s): a `std::future` of `std::async` joins in its destructor. The copies of the new scene are submitted in slices, one on each `poll` once the load is done (the loading screen polls on every tick of its wait, while the demo's scene is idle), spread over the wait's ticks less `kSliceMargin` (the poll's first tick, the last slice's submit and rounding). **The simulation's ticks never wait on the GPU:** the swap is on the wait's last tick whatever the upload has done (what it has not is submitted then and finished by the GPU; the sink draws nothing until the scene is whole). The only thing that holds the wait's black tick is a CPU load that is not done (`poll`: ours, the load being longer than the wait; a headless or test caller that does not poll joins in `finish`, deterministically). The clock the loader reads (`now()`) must be callable from another thread.
#include <array>
#include <cassert>
#include <future>
#include <memory>
#include <optional>
#include <string>

#include "core/clock.h"
#include "host/audio_ring.h"
#include "host/demo_plan.h"
#include "host/demo_source.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/race_swap.h"
#include "host/scene_gpu.h"

namespace kamata::host {

class DemoStage final : public DemoSource {
 public:
  // `holdLateLoad`: `poll` says "not ready" while the CPU load is not done, so that the wait holds its black tick (ours, for a run played by hand: a late load delays the demo, it never stalls a picture); a run that must
  // be reproducible (`--expect`, a recording, a test) passes false: `poll` is always ready and `finish` joins the load, so the tick timeline never depends on the wall clock.
  // No demo is in place at the start (docs/status/k8/memory.md P3: the game loads the first demo at the title's time-out, not at boot): `firstPlan` is the first plan of `planner` (which has made it: its next
  // plan is the second demo's), loaded by the first wait's `beginNext`. `ring` is the run's sound ring (null: no device), lent to each demo's sound as it comes in place (K8 A2, as `PlayerStage` lends it to each race).
  // `ring`, `gpu` and `clock` must outlive the stage.
  DemoStage(const DemoPlan& firstPlan, const DemoPlanner& planner, const RaceOptions& options, std::string disc, AudioRing* ring, const core::Clock& clock, SceneGpu& gpu, bool holdLateLoad);

  void release() override;
  bool hasDemo() const { return current_ != nullptr; }
  bool poll() override;
  const DemoPlan& beginNext() override;
  static constexpr std::uint32_t kSliceMargin = RaceSwap::kSliceMargin;   // ticks of the wait kept free of slices (D813)
  core::Status finish() override;
  void setFrameWord(std::uint32_t frameWord) override { nextPlan_.frameWord = frameWord; }
  const DemoPlan& plan() const override { return currentPlan_; }
  RaceSession& session() override {
    assert(current_ != nullptr && "no demo in place: a wait's finish puts one");
    return *current_->session;
  }
  FrameBuilder& frames() override {
    assert(current_ != nullptr && "no demo in place: a wait's finish puts one");
    return *current_->frames;
  }
  RaceSound* sound() override { return current_ ? current_->sound.get() : nullptr; }
  void useSoundSteps(const core::LiveSoundSteps& steps) override { sounds_ = steps; }
  bool demosHaveSound() override { return true; }   // every demo's race is made with its sound (`prepareDemoRace`, K8 A2), whether or not one is in place
  bool beginPreview(std::int32_t group, std::int32_t timeOfDay) override;
  void endPreview() override;

 private:
  void lendRing(PreparedRace& race) const;
  // Chooses the next demo (once, until `finish`) and starts its load, when it is not the one in place or loading (`beginNext` calls it; a second call does nothing).
  void prefetch();

  std::unique_ptr<PreparedRace> current_;   // null before the first demo and after a `release`
  DemoPlan currentPlan_, nextPlan_;
  bool planned_;           // `nextPlan_` is chosen (true at the start: the first plan)
  core::LiveSoundSteps sounds_ = core::kDefaultSoundSteps;   // the options' volumes the menus left (`useSoundSteps`); the executable's own before the menus' first tick
  bool launched_ = false;  // its load is asked for (or it is the demo in place)
  bool previewing_ = false;              // the music player's preview is loading or in place (`beginPreview`)
  std::optional<DemoPlan> heldNext_;     // the attract's next demo, chosen before the preview: it is the next again after `endPreview`
  SceneGpu& gpu_;
  RaceOptions options_;
  std::string disc_;
  AudioRing* ring_;
  const core::Clock& clock_;
  DemoPlanner planner_;
  RaceSwap swap_;   // the load of the next demo and its swap
};

}  // namespace kamata::host
